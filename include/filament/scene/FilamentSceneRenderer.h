#pragma once

#include <string>
#include <memory>

#include <glm/glm.hpp>
#include <utils/Entity.h>

#include <core/scene/SceneRenderer.h>
#include <core/scene/HighlightSet.h>
#include <core/view/View.h>
#include <filament/scene/FilamentScene.h>
#include <filament/scene/FilamentOverlayScene.h>
#include <filament/data/assets/FilamentCameraAsset3dInstance.h>
#include <filament/lightning/FilamentIBL.h>
#include <filament/scene/config/IblConfig.h>
#include <filament/scene/config/DirectionalLightConfig.h>
#include <filament/scene/config/FilamentViewportConfig.h>
#include <filament/ui/UISurface.h>

namespace filament {
    class Engine;
    class SwapChain;
}

namespace lite {

// Implementação Filament do facade lite::SceneRenderer: a SceneRendererThread
// (D61). A base fornece a render thread, o flush e o ciclo de vida; esta classe
// fornece setup/update/cleanup/finalizeDeletion (todas executando na render
// thread — thread affinity do filament::Engine).
class FilamentSceneRenderer : public SceneRenderer<FilamentScene, FilamentCameraAsset3dInstance> {
public:
    // [DV-44] A UI chega emprestada: ela é uma EngineThread (UIThread), criada
    // pela main antes do primeiro launch (DV-02). O setup a entrega à Scene.
    FilamentSceneRenderer(View* view, int width, int height, CEF_Filament_UIRendererThreaded* ui);
    ~FilamentSceneRenderer() override;

    virtual FilamentCameraAsset3dInstance* getCurrentCamera() override{
        return this->m_camera.get();
    }

    // [D38, D46, D44] Criação das configs, do HighlightSet e do UISurface, para
    // a tarefa de setup do renderer (D49). O renderer é o dono dos originais e
    // os destrói no cleanup, antes do Engine. Só na render thread.
    IblConfig* createIblConfig(const std::string& path, float intensity);
    DirectionalLightConfig* createDirectionalLightConfig(const glm::vec3& color, float intensity,
                                                         const glm::vec3& direction, bool castShadows);
    ViewportConfig* createViewportConfig(int width, int height);
    HighlightSet* createHighlightSet();
    UISurface* createUISurface(uint32_t width, uint32_t height);

    // [DV-30] Overlay genérico do renderer (Pedro, 2026-11-17): cena e view
    // translúcida, com a mesma câmera, desenhadas depois da cena 3D e antes da
    // UI. O gizmo (SceneThread) cria e busca nela por comando (D68). Criada no
    // setup; null antes dele.
    FilamentOverlayScene* getOverlayScene() { return m_overlayScene.get(); }

protected:
    // Fases do ciclo de vida — executam na render thread (ver SceneRenderer.h)
    bool setup() override;              // engine, swapchain, FilamentScene (+ UI do CEF), câmera, overlay
    void update(float dt) override;     // o frame: hooks dos systems + fases de render (§3.8)
    void finalizeDeletion(const std::vector<int>& ids) override;   // [D69] roteia pela Scene dona
    void cleanup() override;            // teardown completo; tolerante a setup parcial

private:
    // Owned and accessed exclusively by the render thread after construction
    filament::Engine* m_engine{nullptr};
    filament::SwapChain* m_swapChain{nullptr};
    std::unique_ptr<FilamentCameraAsset3dInstance> m_camera;

    // [DV-44] A UI, emprestada (a dona é a main).
    CEF_Filament_UIRendererThreaded* m_ui{nullptr};

    // [D38, D46, D44] Originais criados pela tarefa de setup.
    std::unique_ptr<IblConfig> m_iblConfig;
    std::unique_ptr<DirectionalLightConfig> m_directionalLightConfig;
    std::unique_ptr<FilamentViewportConfig> m_viewportConfig;   // [DV-37] a derivada da Filament
    std::unique_ptr<HighlightSet> m_highlightSet;
    std::unique_ptr<UISurface> m_uiSurface;

    // [DV-30] Overlay genérico: a filament::Scene, a view e a Scene lite (com
    // factory própria), criados no setup.
    filament::Scene* m_overlayFilamentScene{nullptr};
    filament::View* m_overlayView{nullptr};
    std::unique_ptr<FilamentOverlayScene> m_overlayScene;
    // void* m_nativeWindowHandle;
};

} // namespace lite
