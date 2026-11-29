#pragma once

#include <core/scene/config/ViewportConfig.h>
#include <editor/ObjectSelectorSystem.h>
#include <filament/data/assets/FilamentAsset3dTransform.h>
#include <filament/scene/FilamentScene.h>

namespace lite {

// Picking sobre a FilamentScene: fixa os parâmetros de template e entrega o
// tamanho do viewport (DV-39). Toda a lógica (unprojection, AABB,
// Möller–Trumbore) é herdada da base agnóstica, que opera só sobre GLM e os
// contratos do core (nenhum recurso Filament).
class FilamentObjectSelectorSystem
    : public ObjectSelectorSystem<::FilamentScene, FilamentAsset3dTransform> {
public:
    ~FilamentObjectSelectorSystem() override = default;

    // [§3.9, D70; DV-39] A CÓPIA do ViewportConfig (o tamanho da view, para o
    // raio do clique), como no gizmo. Buscada na tarefa de setup da SceneThread
    // (Fase 5, item 5) e emprestada.
    void setViewportConfig(ViewportConfig* viewport) { m_viewportConfig = viewport; }

protected:
    glm::vec2 viewportSize() const override {
        // Sem a cópia (antes da tarefa de setup): tamanho nulo, e o clique não atinge nada.
        if (!m_viewportConfig) return glm::vec2(0.0f);
        return glm::vec2(m_viewportConfig->getWidth(), m_viewportConfig->getHeight());
    }

private:
    ViewportConfig* m_viewportConfig = nullptr;
};

} // namespace lite
