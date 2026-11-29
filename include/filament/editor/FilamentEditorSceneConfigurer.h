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
        FilamentCameraAsset3dInstance,
        FilamentInstanceFactory,
        CEF_Filament_UIRendererThreaded
    >
    {
    public:
        
        FilamentEditorSceneConfigurer(
                Asset3dImporter* importer
            ,   FilamentSceneRenderer* renderer
            ,   int width
            ,   int height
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
        m_width(width),
        m_height(height),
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
        virtual std::unique_ptr<GizmoSystem<FilamentOverlayScene, FilamentAsset3dTransform>> getGizmoSystem(FilamentScene* scene) override {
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
            // de lá (R1). TODO [Fase 7]: registrar a tarefa.
            // gizmoSystem->setCamera(
            //     m_renderer->getCurrentCamera());
            // TODO [Fase 7]: o attachTo saiu da lógica (a cena principal é do render, D66).
            // gizmoSystem->attachTo(scene);
            
            return gizmoSystem;
        };
    
        virtual std::unique_ptr<WireframeSystem<FilamentMeshAsset3dInstance>> getWireframeSystem(FilamentScene* scene) override {
            std::unique_ptr<FilamentWireframeSystem> wireframeSystem =
                std::make_unique<FilamentWireframeSystem>(
                    FilamentUtils::getEngine(),
                    scene->getFilamentScene()
                );

            wireframeSystem->initialize(m_width, m_height);
            wireframeSystem->setMaterialPath("D:/Workspace/LiteEngine/core/resources/filament/editor/materials/wireframe.filamat");
            wireframeSystem->setWireframeColor(glm::vec4(1.0f, 1.0f, 1.0f, 0.6f));
            wireframeSystem->attachTo(scene);
            
            return wireframeSystem;
        };

        virtual std::unique_ptr<ObjectSelectorSystem<FilamentScene, FilamentAsset3dTransform>> getObjectSelectorSystem() override {
            std::unique_ptr<FilamentObjectSelectorSystem> objectSelector = std::make_unique<FilamentObjectSelectorSystem>();
            // [DV-42] A câmera do selector é a CÓPIA que o setupSceneThreadCopies
            // entrega; o original do renderer não pode ser lido da SceneThread (R1).
            // objectSelector->setCamera(m_renderer->getCurrentCamera());
            objectSelector->attachTo(m_renderer->getScene());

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
        // O renderer de UI é criado pelo FilamentSceneRenderer::setup() na render
        // thread e pertence à Scene; aqui só se devolve o que já existe.
        virtual CEF_Filament_UIRendererThreaded* getUIRenderer() override {
            return m_renderer->getScene()->getCurrentUI();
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

        int m_width = 0, m_height = 0;

        UIInstance<CEF_Filament_UIRendererThreaded>* m_uiInstance = nullptr;

    };
}
