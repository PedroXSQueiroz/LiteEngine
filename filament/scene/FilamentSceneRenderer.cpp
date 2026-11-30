#include <filament/scene/FilamentSceneRenderer.h>

#include <filament/Engine.h>
#include <filament/SwapChain.h>
#include <filament/View.h>
#include <filament/Viewport.h>
#include <filament/LightManager.h>
#include <utils/EntityManager.h>

#include <filament/assets/instanceFactory/FilamentInstanceFactory.h>
#include <filament/utils/FilamentUtils.h>
#include <CEF/ui/CEF_Filament_UIRendererThreaded.h>

#include <iostream>

namespace lite {

FilamentSceneRenderer::FilamentSceneRenderer(ViewThread* viewThread, CEF_Filament_UIRendererThreaded* ui)
    : SceneRenderer<FilamentScene>(viewThread)
    , m_ui(ui)
{
    // Quem lança a thread é a main (launch(), §3.3).
}

FilamentSceneRenderer::~FilamentSceneRenderer() {
    // THREADING: join aqui, antes da parte derivada do objeto ser destruída
    // (a render thread executa overrides desta classe até o fim do cleanup()).
    stop();
}

// [D38] As configs substituem o setIBL, o addDirectionalLight e o resize: o
// applyChanges de cada uma reproduz o que eles faziam. A criação já aplica os
// valores iniciais. Chamado pela tarefa de setup, na render thread (D49).
IblConfig* FilamentSceneRenderer::createIblConfig(const std::string& path, float intensity) {
    m_iblConfig = std::make_unique<IblConfig>(this, m_engine, m_scene->getFilamentScene(), path, intensity);
    return m_iblConfig.get();
}

DirectionalLightConfig* FilamentSceneRenderer::createDirectionalLightConfig(const glm::vec3& color, float intensity,
                                                                            const glm::vec3& direction, bool castShadows) {
    m_directionalLightConfig = std::make_unique<DirectionalLightConfig>(
        this, m_engine, m_scene->getFilamentScene(), color, intensity, direction, castShadows);
    return m_directionalLightConfig.get();
}

ViewportConfig* FilamentSceneRenderer::createViewportConfig(int width, int height) {
    m_viewportConfig = std::make_unique<FilamentViewportConfig>(
        this, m_scene->getFilamentView(), m_camera.get(), width, height);
    return m_viewportConfig.get();
}

// [D46] Os ids destacados, que o wireframe desenha.
HighlightSet* FilamentSceneRenderer::createHighlightSet() {
    m_highlightSet = std::make_unique<HighlightSet>(this);
    return m_highlightSet.get();
}

// [D44] Textura, quad, material e view da UI.
UISurface* FilamentSceneRenderer::createUISurface(uint32_t width, uint32_t height) {
    m_uiSurface = std::make_unique<UISurface>(this, m_engine, width, height);
    return m_uiSurface.get();
}

bool FilamentSceneRenderer::setup() {
    // --- Engine creation ---
    m_engine = filament::Engine::Builder()
        .backend(filament::Engine::Backend::VULKAN)
        .build();

    if (!m_engine) {
        std::cout << "Vulkan not available, falling back to OpenGL..." << std::endl;
        m_engine = filament::Engine::Builder()
            .backend(filament::Engine::Backend::OPENGL)
            .build();
    }

    if (!m_engine) {
        std::cerr << "FilamentSceneRenderer: failed to create engine" << std::endl;
        return false;
    }

    FilamentUtils::setEngine(m_engine);

    // [D70; DV-48] O handle nativo e o tamanho que a ViewThread publicou antes
    // do ready dela: a main só lança o renderer depois do view.waitReady().
    void* nativeWindow = m_viewThread ? m_viewThread->getNativeWindow() : nullptr;
    if (!nativeWindow) {
        std::cerr << "FilamentSceneRenderer: no native window from the ViewThread" << std::endl;
        return false;  // cleanup() destrói o engine
    }
    const int width = m_viewThread->getWidth();
    const int height = m_viewThread->getHeight();

    // --- SwapChain ---
    m_swapChain = m_engine->createSwapChain(nativeWindow);
    if (!m_swapChain) {
        std::cerr << "FilamentSceneRenderer: failed to create swap chain" << std::endl;
        return false;  // cleanup() destrói o engine
    }

    // --- Scene + factory + UI ---
    filament::Scene* fScene = m_engine->createScene();
    m_scene = std::make_unique<FilamentScene>(
        this,       // [D68] a thread dona da Scene é o renderer
        std::make_unique<FilamentInstanceFactory>(m_engine, fScene),
        m_ui,       // [DV-44] emprestada: a main é a dona da UI
        m_engine->createRenderer(),
        fScene,
        m_engine->createView(),
        m_swapChain
    );

    // --- UI: os recursos GPU são do UISurface, criado pela tarefa de setup [D44] ---

    // --- Camera ---
    // [D34] A câmera é EngineThreadBounded; a thread dona é o renderer.
    m_camera = std::make_unique<FilamentCameraAsset3dInstance>(this, m_engine);

    // --- View setup ---
    auto* view = m_scene->getFilamentView();
    view->setCamera(m_camera->getFilamentCamera());
    view->setScene(m_scene->getFilamentScene());
    view->setPostProcessingEnabled(true);
    view->setViewport({0, 0, (uint32_t)width, (uint32_t)height});
    m_camera->setProjection(45.0f, float(width) / float(height), 0.1f, 2000.0f);

    // --- Overlay [DV-30] ---
    // Cena + view próprias: o que é desenhado nelas compõe POR CIMA da cena 3D,
    // sem ser ocluído por ela, e fica fora do picking da cena principal. Veio
    // do system de render do gizmo e virou recurso genérico do renderer.
    m_overlayFilamentScene = m_engine->createScene();
    m_overlayView = m_engine->createView();
    m_overlayView->setScene(m_overlayFilamentScene);
    // Mesma câmera da cena 3D: nada a sincronizar por frame.
    m_overlayView->setCamera(m_camera->getFilamentCamera());
    m_overlayView->setViewport(view->getViewport());
    // Sem pós-processamento: tone mapping/FXAA lavariam as cores.
    m_overlayView->setPostProcessingEnabled(false);
    // TRANSLUCENT: não limpa a cor, mistura com o que já está no swapchain.
    m_overlayView->setBlendMode(filament::View::BlendMode::TRANSLUCENT);
    m_overlayView->setShadowingEnabled(false);
    m_overlayView->setScreenSpaceRefractionEnabled(false);

    // A Scene lite do overlay: factory própria, apontada para a filament::Scene
    // dele, então tudo o que ela instancia já nasce no overlay. [D68] A thread
    // dona é o renderer.
    m_overlayScene = std::make_unique<FilamentOverlayScene>(
        this,
        std::make_unique<FilamentInstanceFactory>(m_engine, m_overlayFilamentScene),
        m_scene->getFilamentRenderer(),
        m_overlayFilamentScene,
        m_overlayView
    );

    return true;
}

void FilamentSceneRenderer::update(float dt) {
    // [D63, §3.8] Os 6 hooks dos systems desta thread, na ordem de sempre (antes
    // no Scene::update), intercalados com as fases de render da Scene.
    // onFrameBegin e onFrameEnd rodam sempre; os do meio, só se o prepareRender
    // deu certo. A câmera pendente saiu (D34).
    const auto& threadSystems = systems();

    for (auto& system : threadSystems) system->onFrameBegin(dt);

    // (update da UI) [D44] Um upload por frame, quando o frame mudou.
    if (m_uiSurface) m_uiSurface->upload();

    if (m_scene->prepareRender())
    {
        for (auto& system : threadSystems) system->onRenderPrepared(dt);

        for (auto& system : threadSystems) system->preRenderScene(dt);

        m_scene->renderScene();

        for (auto& system : threadSystems) system->postRenderScene(dt);

        // (overlay) [DV-30] Render pass extra dentro do frame já aberto, no
        // lugar onde o gizmo desenhava: a view é TRANSLUCENT, então compõe por
        // cima da cena 3D em vez de limpar a cor.
        if (m_overlayView) m_scene->getFilamentRenderer()->render(m_overlayView);

        // (renderUI) [D44] A UI por cima da cena, dentro do frame aberto.
        if (m_uiSurface) m_uiSurface->render(m_scene->getFilamentRenderer());

        for (auto& system : threadSystems) system->onSceneRendered(dt);

        m_scene->finishRender();
    }

    for (auto& system : threadSystems) system->onFrameEnd(dt);
}

void FilamentSceneRenderer::finalizeDeletion(const std::vector<int>& ids) {
    // [D25, D69] Passo 2 do flush: cada id marcado no flush anterior vai para
    // a Scene dona (principal ou overlay), lida pela referência da
    // D52. Ela libera a GPU da raiz e faz o erase; os filhos ela ignora (saem
    // com a raiz), e eles podem já ter sido desregistrados.
    using FilamentSceneBase = Scene<FilamentAsset3dInstance, FilamentAsset3dTransform,
                                    FilamentInstanceFactory, CEF_Filament_UIRendererThreaded>;

    for (int id : ids) {
        EngineThreadBounded* object = findObject(id);
        if (!object) continue;

        const void* ownerScene = object->getOwnerScene();
        if (!ownerScene) continue;

        // A referência foi gravada como o this da Scene<...> base das duas cenas
        // (FilamentScene e FilamentOverlayScene): volta para esse mesmo tipo.
        auto* scene = static_cast<FilamentSceneBase*>(const_cast<void*>(ownerScene));
        scene->finalizeDeletion(id);
    }
}

void FilamentSceneRenderer::cleanup() {
    // Roda na render thread (thread affinity). Tolerante a setup parcial:
    // falha de engine/swapchain passa pelo mesmo caminho do shutdown normal.

    // [DV-07] Os systems da thread morrem aqui, antes do que eles referenciam
    // e antes do Engine.
    destroySystems();

    // [D38, D46, D44] Originais criados pela tarefa de setup: liberam os
    // recursos de GPU antes do Engine.
    m_uiSurface.reset();
    m_highlightSet.reset();
    m_viewportConfig.reset();
    m_directionalLightConfig.reset();
    m_iblConfig.reset();

    // [DV-30] Overlay: a Scene lite (instâncias e factory) antes da view e da
    // filament::Scene dele, e todos antes da câmera e do Engine.
    m_overlayScene.reset();
    if (m_engine) {
        if (m_overlayView) {
            m_engine->destroy(m_overlayView);
            m_overlayView = nullptr;
        }
        if (m_overlayFilamentScene) {
            m_engine->destroy(m_overlayFilamentScene);
            m_overlayFilamentScene = nullptr;
        }
    }

    if (m_scene) {
        auto* filamentRenderer = m_scene->getFilamentRenderer();
        auto* filamentView     = m_scene->getFilamentView();
        auto* filamentScene    = m_scene->getFilamentScene();

        // [DV-54] O stop da UI saiu: a descida é da main (§3.3, passo 10), e a
        // UI para antes do renderer.

        m_scene.reset();
        m_camera.reset();

        m_engine->destroy(filamentRenderer);
        m_engine->destroy(filamentView);
        m_engine->destroy(filamentScene);
    }

    if (m_engine) {
        if (m_swapChain) {
            m_engine->destroy(m_swapChain);
            m_swapChain = nullptr;
        }

        FilamentUtils::setEngine(nullptr);
        filament::Engine::destroy(&m_engine);  // também zera m_engine
    }
}

} // namespace lite
