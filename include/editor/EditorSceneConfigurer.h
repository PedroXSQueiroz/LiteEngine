#pragma once

#include <core/scene/SceneRenderer.h>
#include <core/scene/SceneConfigurer.h>
#include <core/SceneScopeSystem.h>
#include <core/ui/elements/UIElements.h>
#include <core/assets/importer/Asset3dImporter.h>
#include <core/scene/SceneThread.h>
#include <core/ui/UIThread.h>
#include <core/view/ViewThread.h>
#include <core/input/InputAction.h>
#include <core/input/InputActionEvent.h>
#include <core/input/InputBinding.h>
#include <core/input/InputContext.h>
#include <core/input/RawInputEvent.h>

#include <core/data/assets/Asset3dData.h>
#include <core/data/assets/MaterialData.h>

#include <core/utils/TransformUtils.h>

#include <editor/GizmoSystem.h>
#include <editor/WireframeSystem.h>
#include <editor/ObjectSelectorSystem.h>
#include <editor/systems/EditorNavigationSystem.h>
#include <editor/systems/EditorUIController.h>
#include <editor/UI/UI_Editor_AssetManagerPanel.h>

#include <filament/data/assets/FilamentAsset3dTransform.h>

#include <memory>
#include <set>
#include <utility>
#include <vector>

namespace lite{

    template<
        SceneConcept SceneType, 
        SceneConcept SceneOverlayGizmoType, 
        TransformConcept TransformType,
        Asset3dConcept AssetType,
        MeshAsset3dConcept MeshType,
        Asset3dInstanceFactoryConcept InstanceFactory,
        typename UIRendererType //TODO: CRIAR UM CONCEPT PARA OBRIGAR ESSE TEMPLATE A HERADR DE UIRENDERER?
    >
    class EditorSceneConfigurer : public SceneConfigurer<SceneType>
    {
        public:

        EditorSceneConfigurer(
                Asset3dImporter* importer
            ,   SceneRenderer<SceneType>* renderer
            ,   SceneSerializer* serializer
            ,   SceneDTOMapper<
                    AssetType
                ,   TransformType
                ,   InstanceFactory
                ,   SceneType
                >* sceneMapper
        ): 
            m_assets3dImporter(importer)
        ,   m_renderer(renderer)
        ,   m_serializer(serializer)
        ,   m_sceneMapper(sceneMapper) {};

        // [§3.3, passo 3; DV-52] Nenhuma thread ativa: o configure só registra. Os
        // systems vão para as threads (addSystem, na ordem de hoje), e o resto
        // vira tarefa de setup de cada thread (addSetupTask), que roda quando ela
        // sobe. A Scene e o tamanho da janela só existem dentro das tarefas.
        virtual void configure(ViewThread* viewThread, SceneThread* sceneThread, UIThread* uiThread) override {

            std::unique_ptr<GizmoSystem<SceneOverlayGizmoType, TransformType>> gizmoSystem = getGizmoSystem();
            std::unique_ptr<ObjectSelectorSystem<SceneType, TransformType>> selectorSystem = getObjectSelectorSystem();
            std::unique_ptr<WireframeSystem<MeshType>> wireframeSystem = getWireframeSystem();
            std::unique_ptr<EditorNavigationSystem<TransformType>> navigationSystem = getNavigationSystem();

            // [§2.8] Os ponteiros, pegos antes do std::move: os systems passam a ser
            // das threads, e as tarefas e os handlers os usam emprestados.
            GizmoSystem<SceneOverlayGizmoType, TransformType>* gizmo = gizmoSystem.get();
            ObjectSelectorSystem<SceneType, TransformType>* selector = selectorSystem.get();
            WireframeSystem<MeshType>* wireframe = wireframeSystem.get();
            EditorNavigationSystem<TransformType>* navigation = navigationSystem.get();

            // [§2.8] Seleção → gizmo, ligado aqui como antes. Os dois são da
            // SceneThread, e o callback roda nela.
            selector->m_onSelectedObjectsChange.push_back([gizmo](std::set<Asset3dInstance<TransformType>*> selectedObjects){
                gizmo->setOperatingAssets(
                    std::vector<Asset3dInstance<TransformType>*>(selectedObjects.begin(), selectedObjects.end())
                );
            });

            // [DV-33; §3.9, passo 3] O picking só roda se o gizmo não iniciou uma ação.
            selector->setPickingAllowed([gizmo]() {
                return !gizmo->getCurrentGizmoAction().has_value();
            });

            // [D39, D63] render: o wireframe; scene: gizmo, seleção e navegação, na
            // ordem de hoje.
            m_renderer->addSystem(std::move(wireframeSystem));
            sceneThread->addSystem(std::move(gizmoSystem));
            sceneThread->addSystem(std::move(selectorSystem));
            sceneThread->addSystem(std::move(navigationSystem));

            // [§3.3, §3.12] A ViewThread pede ao renderer a cópia do ViewportConfig
            // depois do start.
            viewThread->setViewportOwner(m_renderer);

            // [§3.3] view: os binds padrão, que são objetos dela; não espera ninguém.
            viewThread->addSetupTask([this, viewThread, sceneThread, uiThread, gizmo, selector, navigation]() {
                createDefaultBinds(viewThread, sceneThread, uiThread, gizmo, selector, navigation);
            });

            // [§3.3] render: o default_scene.le (populateFromDto → create, como
            // antes) e a parte do backend (configs, HighlightSet, UISurface e o
            // resto do wireframe, DV-49).
            m_renderer->addSetupTask([this, viewThread, wireframe]() {
                loadScene3dInstances(m_renderer->getScene());
                setupRenderThread(viewThread, wireframe);
            });

            // [§3.3] scene: o selector consulta a Scene do renderer, que já existe
            // (DV-49); depois, as cópias e o gizmo (finds com espera, D67).
            sceneThread->addSetupTask([this, gizmo, selector, navigation]() {
                selector->attachTo(m_renderer->getScene());
                setupSceneThread(selector, gizmo, navigation);
            });

            // [§3.3, D65] ui: no ui_ready, a cópia do UISurface e os painéis (o
            // configureUI de antes).
            uiThread->addSetupTask([this, uiThread]() {
                setupUIThread();
                configureUI(m_renderer->getScene(), uiThread);
            });
        };

        public:
        //--------------------------------------------------------------------------------------------------------
        //SYSTEMS
        //--------------------------------------------------------------------------------------------------------
        // [DV-52] Sem a Scene: o configure roda antes de ela existir.
        virtual std::unique_ptr<GizmoSystem<SceneOverlayGizmoType, TransformType>> getGizmoSystem() = 0;

        virtual std::unique_ptr<WireframeSystem<MeshType>> getWireframeSystem() = 0;

        virtual std::unique_ptr<ObjectSelectorSystem<SceneType, TransformType>> getObjectSelectorSystem() = 0;

        virtual std::unique_ptr<EditorNavigationSystem<TransformType>> getNavigationSystem() = 0;   // [DV-41] template

        SceneRenderer<SceneType>* m_renderer;
        //--------------------------------------------------------------------------------------------------------
        //SETUP TASKS
        //--------------------------------------------------------------------------------------------------------
        protected:

        // [DV-52] As partes das tarefas de setup com tipos do backend, que a
        // implementação fornece. Cada uma roda na thread da sua tarefa.

        // Render thread, depois do load da cena: as configs, o HighlightSet, o
        // UISurface e o resto do wireframe (DV-49). O tamanho vem da ViewThread (D70).
        virtual void setupRenderThread(ViewThread* viewThread, WireframeSystem<MeshType>* wireframe) = 0;

        // SceneThread: as cópias da câmera, do ViewportConfig e do HighlightSet, e o gizmo.
        virtual void setupSceneThread(
                ObjectSelectorSystem<SceneType, TransformType>* selector
            ,   GizmoSystem<SceneOverlayGizmoType, TransformType>* gizmo
            ,   EditorNavigationSystem<TransformType>* navigation) = 0;

        // UIThread, no ui_ready, antes dos painéis: a cópia do UISurface.
        virtual void setupUIThread() = 0;

        //--------------------------------------------------------------------------------------------------------
        //INPUT
        //--------------------------------------------------------------------------------------------------------
        // [§3.3, §3.12; DV-53] A tarefa de setup da ViewThread: os binds padrão,
        // que reproduzem a entrada da main antiga, num contexto só e sem consumo
        // (Pedro: "Um só, e devem ser de forma 'unificada'"). Os handlers
        // capturam por valor (R14) e rodam na thread de destino, pelo invoke
        // (D42); o system recebe o evento e faz o resto (DV-40).
        void createDefaultBinds(
                ViewThread* viewThread
            ,   SceneThread* sceneThread
            ,   UIThread* uiThread
            ,   GizmoSystem<SceneOverlayGizmoType, TransformType>* gizmo
            ,   ObjectSelectorSystem<SceneType, TransformType>* selector
            ,   EditorNavigationSystem<TransformType>* navigation)
        {
            auto context = std::make_unique<InputContext>(viewThread, 0);

            // Uma ação por entrada: a ViewThread guarda nela o valor e a fase.
            auto newAction = [viewThread](INPUT_ACTION_TYPES type) {
                auto action = std::make_unique<InputAction>(viewThread, type);
                const int actionId = action->getId();
                viewThread->addAction(std::move(action));
                return actionId;
            };

            // Tecla ou botão, com gatilho.
            auto bindKey = [viewThread, &context](INPUT_KEYS key, INPUT_TRIGGERS trigger, int actionId,
                                                  InputBinding::Handler handler, EngineThread* target) {
                auto binding = std::make_unique<InputBinding>(viewThread, key, actionId, std::move(handler), target);
                binding->setTrigger(trigger);
                context->addBinding(std::move(binding));
            };

            // Pressionar e soltar: dois binds com o mesmo handler, e o valor diz
            // qual (1 ao pressionar, 0 ao soltar).
            auto bindPressAndRelease = [&bindKey](INPUT_KEYS key, int actionId,
                                                  InputBinding::Handler handler, EngineThread* target) {
                bindKey(key, INPUT_TRIGGERS::PRESSED, actionId, handler, target);
                bindKey(key, INPUT_TRIGGERS::RELEASED, actionId, std::move(handler), target);
            };

            // Eixo, sem gatilho: dispara em todo frame com valor. No MOUSE, o
            // valor é o delta, e o evento leva a posição.
            auto bindAxis = [viewThread, &context](INPUT_ANALOGS axis, int actionId,
                                                   InputBinding::Handler handler, EngineThread* target) {
                context->addBinding(std::make_unique<InputBinding>(viewThread, axis, actionId, std::move(handler), target));
            };

            // Botão direito: liga e desliga olhar + mover.
            bindPressAndRelease(INPUT_KEYS::MOUSE_RIGHT, newAction(INPUT_ACTION_TYPES::BUTTON),
                [navigation](const EventType& event) {
                    navigation->onLookToggle(static_cast<const InputActionEvent&>(event));
                }, sceneThread);

            // W/S/D/A/Espaço/Ctrl esquerdo: frente, trás, direita, esquerda, sobe e desce.
            const std::pair<INPUT_KEYS, NAVIGATION_MOVEMENTS> movements[] = {
                { INPUT_KEYS::KEY_W,     NAVIGATION_MOVEMENTS::FRONT },
                { INPUT_KEYS::KEY_S,     NAVIGATION_MOVEMENTS::BACK  },
                { INPUT_KEYS::KEY_D,     NAVIGATION_MOVEMENTS::RIGHT },
                { INPUT_KEYS::KEY_A,     NAVIGATION_MOVEMENTS::LEFT  },
                { INPUT_KEYS::KEY_SPACE, NAVIGATION_MOVEMENTS::UP    },
                { INPUT_KEYS::KEY_LCTRL, NAVIGATION_MOVEMENTS::DOWN  },
            };
            for (const std::pair<INPUT_KEYS, NAVIGATION_MOVEMENTS>& entry : movements) {
                const NAVIGATION_MOVEMENTS movement = entry.second;
                bindPressAndRelease(entry.first, newAction(INPUT_ACTION_TYPES::BUTTON),
                    [navigation, movement](const EventType& event) {
                        navigation->onMovement(movement, static_cast<const InputActionEvent&>(event));
                    }, sceneThread);
            }

            // Mouse: o delta vira olhar (com o botão direito segurado), e a posição
            // refaz o raio do arrasto do gizmo, como o digestInput em todo evento.
            const int pointerAction = newAction(INPUT_ACTION_TYPES::AXIS_2D);
            bindAxis(INPUT_ANALOGS::MOUSE, pointerAction,
                [navigation](const EventType& event) {
                    navigation->onLook(static_cast<const InputActionEvent&>(event));
                }, sceneThread);
            bindAxis(INPUT_ANALOGS::MOUSE, pointerAction,
                [gizmo](const EventType& event) {
                    gizmo->onPointerMove(static_cast<const InputActionEvent&>(event));
                }, sceneThread);

            // Botão esquerdo: o gizmo trata primeiro, porque o bind dele vem antes e
            // os invokes rodam na ordem (DV-40). Pressionar acha a peça, e soltar
            // termina o arrasto. Depois, o clique vira um pedido de picking,
            // aditivo com o Shift esquerdo segurado (§3.9).
            const int clickAction = newAction(INPUT_ACTION_TYPES::BUTTON);
            bindPressAndRelease(INPUT_KEYS::MOUSE_LEFT, clickAction,
                [gizmo](const EventType& event) {
                    gizmo->onPointerButton(static_cast<const InputActionEvent&>(event));
                }, sceneThread);
            bindKey(INPUT_KEYS::MOUSE_LEFT, INPUT_TRIGGERS::PRESSED, clickAction,
                [selector](const EventType& event) {
                    const auto& click = static_cast<const InputActionEvent&>(event);
                    selector->requestPick(click.pointer, click.pressedKeys.contains(INPUT_KEYS::KEY_LSHIFT));
                }, sceneThread);

            // Bruto: a entrada inteira do frame vai para a UI (o sendInputEvent de antes).
            UIRendererType* ui = getUIRenderer();
            context->addBinding(std::make_unique<InputBinding>(viewThread,
                [ui](const EventType& event) {
                    ui->sendInputEvent(static_cast<const RawInputEvent&>(event).input);
                }, uiThread));

            viewThread->pushContext(std::move(context));
        }
        //--------------------------------------------------------------------------------------------------------
        //UI
        //--------------------------------------------------------------------------------------------------------
        protected:

        const std::string SCENE_PATH = "D:/lite_resources/default_scene.le";

        virtual UIRendererType* getUIRenderer() = 0;
        
        virtual UIInstance<UIRendererType>* getUIInstance(SceneType* scene) = 0;

        virtual UIPanelElement<UIRendererType>* createPanel(UIRendererType* renderer) = 0;

        virtual UITextElement<UIRendererType>* createText(UIRendererType* renderer) = 0;

        virtual UITextInputElement<UIRendererType>* createTextInput(UIRendererType* renderer, std::string label) = 0;

        virtual UIButtonElement<UIRendererType>* createButton(UIRendererType* renderer, std::string label) = 0;

        virtual UITreeElement<UIRendererType, Node*>* createTreeView(UIRendererType* renderer) = 0;

        virtual UI_Editor_AssetManagerPanel<UIRendererType>* createAssetManagerPanel(UIRendererType* renderer) = 0;

        SceneType* configureUI(SceneType* scene, EngineThread* owerThread){
            UIRendererType* uiRenderer = getUIRenderer();
            UIInstance<UIRendererType>* uiInstance = this->getUIInstance(scene);

            UIPanelElement<UIRendererType>* root = nullptr;
            if (!(root = uiInstance->start())) {
                std::cerr << "Failed to start UIRenderer" << std::endl;
                return nullptr;
            }

            root->addChildComponent(
                std::unique_ptr<UI_Editor_AssetManagerPanel<UIRendererType>>(createAssetManagerPanel(uiRenderer)), 
                0, 
                0,
                1,
                1,
                HorizontalAlign::Stretch,
                VerticalAlign::End,
                100,
                20
            );


            // // [DV-46] Os painéis possuem os filhos: cada elemento entra como
            // // unique_ptr, e os ponteiros daqui ficam emprestados.
            // UIPanelElement<UIRendererType>* leftPanel = createPanel(uiRenderer);
            // root->addChildComponent(std::unique_ptr<UIElement<UIRendererType>>(leftPanel), 0, 0);

            // UITextElement<UIRendererType>* uiText = createText(uiRenderer);
            // leftPanel->addChildComponent(std::unique_ptr<UIElement<UIRendererType>>(uiText), 0, 0, 1, 2);

            // UITextInputElement<UIRendererType>* uiInput = createTextInput(uiRenderer, "Modelo");
            // leftPanel->addChildComponent(std::unique_ptr<UIElement<UIRendererType>>(uiInput), 1, 0, 1, 2);


            // std::unique_ptr<UIButtonElement<UIRendererType>> loadModelButton = std::unique_ptr<UIButtonElement<UIRendererType>>(createButton(uiRenderer, "Carregar"));
            // // [O1/R14] Captura por VALOR: o callback roda depois que configureUI
            // // retorna (clique na thread de UI do CEF); com [&], scene e uiInput
            // // seriam referências a locais de uma pilha que já não existe.
            // loadModelButton->registerEvent("click", [this, scene, uiInput](UIRendererType*, int, std::string) {
            //     std::cout << "load model invoked" << std::endl;
            //     Asset3dData rootNode;
            //     std::vector<std::unique_ptr<MaterialData>> materials;
                
            //     // if (importer->import(uiInput->getText(), rootNode, materials)) {
            //     //     scene->create(
            //     //         rootNode,
            //     //         materials,
            //     //         TransformUtils<FilamentAsset3dTransform>::build(),
            //     //         true
            //     //     );
            //     // }
            // });

            // std::unique_ptr<UIButtonElement<UIRendererType>> deleteModelButton = std::unique_ptr<UIButtonElement<UIRendererType>>(createButton(uiRenderer, "Deletar"));
            // // [O1/R14] Captura por valor, mesmo motivo do Carregar.
            // deleteModelButton->registerEvent("click", [this, scene, uiInput](UIRendererType*, int, std::string) {
            //     //TODO: OBTER INSTANCIAS SELECIONADAS, RETORNAR m_selectedObjects DE DENTRO DO SELECTOR
            //     // REMOVER DA CENA. LIMPAR MEMÓRIA
                
            // });

            // std::unique_ptr<UIButtonElement<UIRendererType>> saveSceneButton = std::unique_ptr<UIButtonElement<UIRendererType>>(createButton(uiRenderer, "Salvar"));
            // // [D59; §3.14] Salvar = find das raízes + cópias profundas + DTO e
            // // serialização na UIThread (o clique chega pelo OnQuery, na TID_UI).
            // saveSceneButton->registerEvent("click",  [
            //     scene, 
            //     sceneMapper = m_sceneMapper, 
            //     serializer = m_serializer,
            //     savePath = SCENE_PATH](UIRendererType*, int, std::string){

            //     // [R5] isDeleted() primeiro; só as raízes (os filhos vêm na cópia profunda).
            //     std::future<CopyList> found = scene->find([](AssetType* node) {
            //         return !node->isDeleted() && node->parent == nullptr;
            //     });

            //     CopyList copies;
            //     try {
            //         copies = found.get();   // [§3.2] a UIThread pode esperar o renderer
            //     } catch (const std::future_error&) {
            //         return;   // [D54] o renderer parou: nada a salvar
            //     }

            //     std::vector<AssetType*> roots;
            //     roots.reserve(copies.size());
            //     for (const std::unique_ptr<EngineThreadBounded>& copy : copies) {
            //         if (auto* root = dynamic_cast<AssetType*>(copy.get())) roots.push_back(root);
            //     }

            //     SceneDTO sceneDto = sceneMapper->buildBaseSceneDto(scene);
            //     std::vector<std::unique_ptr<Asset3dInstanceDTO>> instancesDto = sceneMapper->buildInstace3dDtos(roots);
            //     sceneDto.instances.insert(
            //         sceneDto.instances.end(),
            //         std::make_move_iterator(instancesDto.begin()),
            //         std::make_move_iterator(instancesDto.end())
            //     );

            //     serializer->save(sceneDto, savePath);

            // });

            // leftPanel->addChildComponent(std::move(loadModelButton), 2, 0);
            // leftPanel->addChildComponent(std::move(deleteModelButton), 2, 1);
            // leftPanel->addChildComponent(std::move(saveSceneButton), 3, 0);

            // std::unique_ptr<UIPanelElement<UIRendererType>> treeScenePanel = std::unique_ptr<UIPanelElement<UIRendererType>>(createPanel(uiRenderer));
            // std::unique_ptr<UITreeElement<UIRendererType, Node*>> treeScene = std::unique_ptr<UITreeElement<UIRendererType, Node*>>(createTreeView(uiRenderer));
            
            // // O id da tree só é definitivo depois do draw() (todo draw gera id novo)
            // uiInstance->registerComponent(treeScene.get());
            
            // treeScenePanel->addChildComponent(std::move(treeScene), 0, 0, 1, 1);
            // root->addChildComponent(std::move(treeScenePanel), 0, 0);

            root->draw();

            //TODO: CREATE A WAY TO GET CHILD COMPONENTS BY ROW AND COLUMN COORDINATES
            // int treeScenePanelId = root->m_childElements[1].getElement()->getId();

            // // A tree é populada no postInit do controller, quando a cena já tem instâncias
            // std::unique_ptr<EditorUIController<SceneType, TransformType, UIRendererType>> editorController = std::make_unique<EditorUIController<SceneType, TransformType, UIRendererType>>(
            //     scene,
            //     uiInstance,
            //     treeScenePanelId
            // );
            // owerThread->addSystem(std::move( editorController ) );

            return scene;
        };

        //--------------------------------------------------------------------------------------------------------
        //OBJECTS
        //--------------------------------------------------------------------------------------------------------
        Asset3dImporter* m_assets3dImporter;

        SceneSerializer* m_serializer;

        SceneDTOMapper<
                    AssetType
                ,   TransformType
                ,   InstanceFactory
                ,   SceneType
                >* m_sceneMapper;

        SceneType* loadScene3dInstances(SceneType* scene){
            // Asset3dData rootNode;
            // std::vector<std::unique_ptr<MaterialData>> materials;
            
            // if (m_assets3dImporter->import(
            //     // "D:/Workspace/LiteEngine/test-resources/simple_sphere.fbx"
            //     "C:/Users/pixqu/Downloads/Jason Stalhart/Base_Mesh/Aiden_Stallhart_BaseMesh_skeleton_Ver1.fbx"
            //     , rootNode, materials)) {
            //     scene->create(
            //         rootNode,
            //         materials,
            //         TransformUtils<TransformType>::build(),
            //         true
            //     );
                
            // }

            std::optional<SceneDTO> sceneDtoResult = m_serializer->load(SCENE_PATH);
            if(sceneDtoResult.has_value())
            {
                m_sceneMapper->populateFromDto(scene, sceneDtoResult.value());
            }

            return scene;
        };

    };

}