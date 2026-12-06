#pragma once

#include <editor/EditorSceneConfigurer.h>
#include <filament/scene/FilamentScene.h>
#include <filament/scene/FilamentSceneRenderer.h>
#include <filament/scene/FilamentOverlayScene.h>
#include <filament/data/assets/FilamentAsset3dTransform.h>
#include <filament/data/assets/FilamentAsset3dInstance.h>
#include <filament/data/assets/FilamentMeshAsset3dInstance.h>
#include <filament/editor/FilamentWireframeSystem.h>
#include <filament/editor/FilamentGizmoSystem.h>
#include <filament/editor/FilamentObjectSelectorSystem.h>
#include <filament/utils/FilamentUtils.h>
#include <CEF/ui/CEF_Filament_UIRendererThreaded.h>
#include <CEF/ui/CEF_Filament_UIInstance.h>
#include <CEF/ui/elements/CEF_UIElements.h>
#include <CEF/editor/CEF_Filament_AssetManagerPanel.h>

#include <editor/GizmoSystem.h>
#include <editor/WireframeSystem.h>
#include <editor/ObjectSelectorSystem.h>
#include <editor/systems/EditorNavigationSystem.h>
#include <core/scene/HighlightSet.h>
#include <core/scene/config/ViewportConfig.h>

namespace lite{

    class FilamentEditorSceneConfigurer: public EditorSceneConfigurer<
        FilamentScene,
        FilamentOverlayScene,
        FilamentAsset3dTransform,
        FilamentAsset3dInstance,
        FilamentMeshAsset3dInstance,
        FilamentInstanceFactory,
        CEF_Filament_UIRendererThreaded
    >
    {
    public:

        // [DV-52] Sem o width/height: o tamanho da janela só existe depois do
        // view.waitReady(), e as tarefas de setup o leem da ViewThread (D70).
        FilamentEditorSceneConfigurer(
                Asset3dImporter* importer
            ,   FilamentSceneRenderer* renderer
            ,   UIInstance<CEF_Filament_UIRendererThreaded>* uiInstance
            ,   SceneSerializer* serializer
            ,   SceneDTOMapper<
                    FilamentAsset3dInstance
                ,   FilamentAsset3dTransform
                ,   FilamentInstanceFactory
                ,   FilamentScene
                >* sceneMapper
            ):
        EditorSceneConfigurer(importer, renderer, serializer, sceneMapper),
        m_uiInstance(uiInstance)
        {};

        // [Fase 5, item 5; §3.3; DV-42, DV-43] A tarefa de setup da SceneThread,
        // que o configurer registra na Fase 7 (addSetupTask). Roda na SceneThread:
        //   1. find com espera de cada cópia, no renderer, que está no laço de
        //      pré-início com flush (D67);
        //   2. cada cópia vai para o system que a possui (Pedro: "a posse vá
        //      para os systems"): a câmera para a navegação, que escreve nela; o
        //      HighlightSet para o selector; um ViewportConfig para o selector e
        //      outro para o gizmo, que só leem;
        //   3. o selector e o gizmo pegam a câmera emprestada da navegação. Sem
        //      navegação, ninguém possui a câmera, e eles ficam sem ela;
        //   4. o gizmo se cria (createGizmo, DV-30 e DV-34) na cena de overlay.
        void setupSceneThreadCopies(
                FilamentObjectSelectorSystem* selector
            ,   FilamentGizmoSystem* gizmo
            ,   EditorNavigationSystem<FilamentAsset3dTransform>* navigation
        ) {
            // [§3.7] Objetos fora de uma Scene: find sem filtro, direto na dona.
            auto findCopy = [this](std::function<bool(EngineThreadBounded*)> isWanted) -> std::unique_ptr<EngineThreadBounded> {
                FindCommand command;
                command.match = [isWanted](EngineThreadBounded* object) {
                    return !object->isDeleted() && isWanted(object);   // [R5] isDeleted() primeiro
                };
                command.promise = std::make_shared<std::promise<CopyList>>();
                std::future<CopyList> found = command.promise->get_future();
                m_renderer->enqueue(std::move(command));
                try {
                    // [§3.2] A SceneThread pode esperar o renderer.
                    CopyList copies = found.get();
                    for (std::unique_ptr<EngineThreadBounded>& copy : copies) {
                        if (copy) return std::move(copy);
                    }
                } catch (const std::future_error&) {
                    // [D54] O renderer parou: a promise foi quebrada.
                }
                return nullptr;
            };

            auto isCamera = [](EngineThreadBounded* object) { return dynamic_cast<FilamentCameraAsset3dInstance*>(object) != nullptr; };
            auto isViewport = [](EngineThreadBounded* object) { return dynamic_cast<ViewportConfig*>(object) != nullptr; };
            auto isHighlight = [](EngineThreadBounded* object) { return dynamic_cast<HighlightSet*>(object) != nullptr; };

            if (navigation) {
                navigation->setCamera(takeCopyAs<CameraAsset3dInstance<FilamentAsset3dTransform>>(findCopy(isCamera)));
            }
            CameraAsset3dInstance<FilamentAsset3dTransform>* camera = navigation ? navigation->getCamera() : nullptr;

            if (selector) {
                selector->setCamera(camera);
                selector->setViewportConfig(takeCopyAs<ViewportConfig>(findCopy(isViewport)));
                selector->setHighlightSet(takeCopyAs<HighlightSet>(findCopy(isHighlight)));
            }
            if (gizmo) {
                gizmo->setCamera(camera);
                gizmo->setViewportConfig(takeCopyAs<ViewportConfig>(findCopy(isViewport)));
                // A cena de overlay é do renderer (DV-30); o create e o find dela
                // podem ser chamados de outra thread (D68).
                gizmo->createGizmo(static_cast<FilamentSceneRenderer*>(m_renderer)->getOverlayScene());
            }
        }

    protected:
        //--------------------------------------------------------------------------------------------------------
        //SETUP TASKS [§3.3; DV-52]
        //--------------------------------------------------------------------------------------------------------
        // Render thread, depois do load da cena. As configs repetem os valores do
        // setIBL e do addDirectionalLight de antes (D38), e o tamanho é o que a
        // ViewThread publicou (D70). O wireframe criado no configure ganha o que
        // só existe agora (Pedro: "Criar antes, completar depois", DV-49).
        virtual void setupRenderThread(ViewThread* viewThread, WireframeSystem<FilamentMeshAsset3dInstance>* wireframe) override {
            auto* renderer = static_cast<FilamentSceneRenderer*>(m_renderer);
            FilamentScene* scene = renderer->getScene();
            const int width = viewThread->getWidth();
            const int height = viewThread->getHeight();

            renderer->createIblConfig("D:/Workspace/LiteEngine/3rd_party/filament/out/samples/assets/ibl/lightroom_14b", 30000.0f);
            renderer->createDirectionalLightConfig({1.0f, 1.0f, 0.95f}, 100000.0f, {0.6f, -1.0f, -0.8f}, false);
            renderer->createViewportConfig(width, height);
            HighlightSet* highlightSet = renderer->createHighlightSet();
            renderer->createUISurface(static_cast<uint32_t>(width), static_cast<uint32_t>(height));

            if (auto* filamentWireframe = dynamic_cast<FilamentWireframeSystem*>(wireframe)) {
                filamentWireframe->setEngine(FilamentUtils::getEngine());
                filamentWireframe->setFilamentScene(scene->getFilamentScene());
                filamentWireframe->initialize(static_cast<uint32_t>(width), static_cast<uint32_t>(height));
                filamentWireframe->attachTo(scene);
                filamentWireframe->setHighlightSet(highlightSet);   // [D46] o original
            }
        }

        // SceneThread: as cópias e o gizmo, pelo setupSceneThreadCopies (Fase 5).
        virtual void setupSceneThread(
                ObjectSelectorSystem<FilamentScene, FilamentAsset3dTransform>* selector
            ,   GizmoSystem<FilamentOverlayScene, FilamentAsset3dTransform>* gizmo
            ,   EditorNavigationSystem<FilamentAsset3dTransform>* navigation) override {
            setupSceneThreadCopies(
                dynamic_cast<FilamentObjectSelectorSystem*>(selector),
                dynamic_cast<FilamentGizmoSystem*>(gizmo),
                navigation
            );
        }

        // UIThread, no ui_ready (TID_UI): a cópia do UISurface, onde o OnPaint
        // põe os frames (DV-47). Antes dela, o OnPaint não comita (D65).
        virtual void setupUIThread() override {
            FindCommand command;   // [§3.7] fora de uma Scene: find sem filtro, direto na dona
            command.match = [](EngineThreadBounded* object) {
                return !object->isDeleted() && dynamic_cast<UISurface*>(object) != nullptr;   // [R5] isDeleted() primeiro
            };
            command.promise = std::make_shared<std::promise<CopyList>>();
            std::future<CopyList> found = command.promise->get_future();
            m_renderer->enqueue(std::move(command));
            try {
                CopyList copies = found.get();   // [§3.2] a UIThread pode esperar o renderer
                for (std::unique_ptr<EngineThreadBounded>& copy : copies) {
                    if (std::unique_ptr<UISurface> surface = takeCopyAs<UISurface>(std::move(copy))) {
                        getUIRenderer()->setUISurface(std::move(surface));
                        break;
                    }
                }
            } catch (const std::future_error&) {
                // [D54] O renderer parou: a promise foi quebrada, e o OnPaint fica sem onde comitar.
            }
        }

    private:
        // [DV-43] A cópia chega do find como EngineThreadBounded; a posse passa
        // para o tipo do system que a guarda. Nula se o tipo não bate.
        template <typename CopyType>
        static std::unique_ptr<CopyType> takeCopyAs(std::unique_ptr<EngineThreadBounded> copy) {
            auto* typed = dynamic_cast<CopyType*>(copy.get());
            if (!typed) return nullptr;
            copy.release();
            return std::unique_ptr<CopyType>(typed);
        }

    private:
        //--------------------------------------------------------------------------------------------------------
        //SYSTEMS
        //--------------------------------------------------------------------------------------------------------
        virtual std::unique_ptr<GizmoSystem<FilamentOverlayScene, FilamentAsset3dTransform>> getGizmoSystem() override {
            // [DV-30] As peças voltaram para a lógica do gizmo, que as cria por
            // comando no createGizmo (tarefa de setup da SceneThread).
            GizmoParts gizmo = lite::gizmo::buildGizmoParts(
                m_assets3dImporter,
                "C:/Users/pixqu/Downloads/transform_gizmo (1)/gizmo_move_x.fbx",
                "C:/Users/pixqu/Downloads/transform_gizmo (1)/gizmo_move_y.fbx",
                "C:/Users/pixqu/Downloads/transform_gizmo (1)/gizmo_move_z.fbx",
                "C:/Users/pixqu/Downloads/transform_gizmo (1)/gizmo_rotate_x.fbx",
                "C:/Users/pixqu/Downloads/transform_gizmo (1)/gizmo_rotate_y.fbx",
                "C:/Users/pixqu/Downloads/transform_gizmo (1)/gizmo_rotate_z.fbx",
                "C:/Users/pixqu/Downloads/transform_gizmo (1)/gizmo_scale_x.fbx",
                "C:/Users/pixqu/Downloads/transform_gizmo (1)/gizmo_scale_y.fbx",
                "C:/Users/pixqu/Downloads/transform_gizmo (1)/gizmo_scale_z.fbx"
            );

            // TODO: CALCULAR ISSO FORA DO CLIQUE PODE SER "CARO", REVER ISSO
            // // Posição do clique capturada no evento (ev já pode ser outro evento
            // // do mesmo frame); viewport real da janela (FULLSCREEN_DESKTOP =
            // // resolução do desktop, não SCREEN_WIDTH/HEIGHT)
            // int winW = fbW, winH = fbH;
            // SDL_GetWindowSize(window, &winW, &winH);
            // [DV-30] System da SceneThread: sem engine; o tamanho da view vem da
            // cópia do ViewportConfig.
            std::unique_ptr<lite::FilamentGizmoSystem> gizmoSystem =
                std::make_unique<lite::FilamentGizmoSystem>(
                    std::move(gizmo)
                );
            // [DV-42] A câmera e o ViewportConfig do gizmo são as CÓPIAS que o
            // setupSceneThreadCopies (tarefa de setup da SceneThread) entrega; ele
            // também chama o createGizmo. O original do renderer não pode ser lido
            // de lá (R1). O attachTo saiu da lógica (a cena principal é do render, D66).

            return gizmoSystem;
        };
    
        virtual std::unique_ptr<WireframeSystem<FilamentMeshAsset3dInstance>> getWireframeSystem() override {
            // [DV-49] Criado sem o Engine e sem a cena, que só existem depois do
            // setup do renderer: o setupRenderThread os entrega, junto com o
            // tamanho (initialize), a Scene (attachTo) e o HighlightSet.
            std::unique_ptr<FilamentWireframeSystem> wireframeSystem =
                std::make_unique<FilamentWireframeSystem>(nullptr, nullptr);

            wireframeSystem->setMaterialPath("D:/Workspace/LiteEngine/core/resources/filament/editor/materials/wireframe.filamat");
            wireframeSystem->setWireframeColor(glm::vec4(1.0f, 1.0f, 1.0f, 0.6f));

            return wireframeSystem;
        };

        virtual std::unique_ptr<ObjectSelectorSystem<FilamentScene, FilamentAsset3dTransform>> getObjectSelectorSystem() override {
            std::unique_ptr<FilamentObjectSelectorSystem> objectSelector = std::make_unique<FilamentObjectSelectorSystem>();
            // [DV-42] A câmera do selector é a CÓPIA que o setupSceneThreadCopies
            // entrega; o original do renderer não pode ser lido da SceneThread (R1).
            // [DV-49] O attachTo foi para a tarefa de setup da SceneThread: a Scene
            // só existe depois do setup do renderer.

            return objectSelector;
        };

        virtual std::unique_ptr<EditorNavigationSystem<FilamentAsset3dTransform>> getNavigationSystem() override {
            // [DV-41] O callback saiu: a navegação escreve na cópia da câmera, que a
            // tarefa de setup da SceneThread entrega (setupSceneThreadCopies).
            return std::make_unique<EditorNavigationSystem<FilamentAsset3dTransform>>();
        };

        //--------------------------------------------------------------------------------------------------------
        //UI
        //--------------------------------------------------------------------------------------------------------
        // [DV-44, DV-52] A UI é da main, e o UIInstance a tem desde a construção.
        // Pela Scene não dá: a tarefa de setup da ViewThread (os binds) a pede
        // antes de o renderer subir.
        virtual CEF_Filament_UIRendererThreaded* getUIRenderer() override {
            return m_uiInstance->getRenderer();
        };

        virtual UIInstance<CEF_Filament_UIRendererThreaded>* getUIInstance(FilamentScene* scene) override {
            return m_uiInstance;
        };

        virtual UIPanelElement<CEF_Filament_UIRendererThreaded>* createPanel(CEF_Filament_UIRendererThreaded* renderer) override {
            return new CEF_UIPanelElement(renderer);
        };

        virtual UITextElement<CEF_Filament_UIRendererThreaded>* createText(CEF_Filament_UIRendererThreaded* renderer) override {
            return new CEF_UITextElement(renderer);
        };

        virtual UITextInputElement<CEF_Filament_UIRendererThreaded>* createTextInput(CEF_Filament_UIRendererThreaded* renderer, std::string label) override {
            return new CEF_UITextInputElement(renderer, label);
        };

        virtual UIButtonElement<CEF_Filament_UIRendererThreaded>* createButton(CEF_Filament_UIRendererThreaded* renderer, std::string label) override {
            return new CEF_UIButtonElement(renderer, label);
        };

        virtual UITreeElement<CEF_Filament_UIRendererThreaded, Node*>* createTreeView(CEF_Filament_UIRendererThreaded* renderer) override {
            return new CEF_UITreeElement<Node*>(renderer);
        }

        virtual UI_Editor_AssetManagerPanel<CEF_Filament_UIRendererThreaded>* createAssetManagerPanel(CEF_Filament_UIRendererThreaded* renderer) override {
            return new CEF_Filament_AssetManagerPanel(renderer);
        }


        UIInstance<CEF_Filament_UIRendererThreaded>* m_uiInstance = nullptr;

    };
}
