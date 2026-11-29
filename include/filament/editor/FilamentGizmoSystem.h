#pragma once

#include <editor/GizmoSystem.h>
#include <filament/data/assets/FilamentAsset3dInstance.h>
#include <filament/data/assets/FilamentCameraAsset3dInstance.h>
#include <filament/scene/FilamentOverlayScene.h>
#include <core/scene/config/ViewportConfig.h>
#include <core/concepts/EngineConcepts.h>

#include <filament/Engine.h>
#include <filament/Scene.h>
#include <filament/View.h>
#include <utils/Entity.h>

#include <memory>

namespace lite {

// Implementação Filament do GizmoSystem, system da SceneThread (DV-30): o
// create do gizmo inteiro na cena de overlay (DV-34), que é comando ao
// renderer (o transform do backend é daqui), e o tamanho da view, lido da
// cópia do ViewportConfig. O desenho é do overlay genérico do renderer.
class FilamentGizmoSystem
    : public GizmoSystem<FilamentOverlayScene, FilamentAsset3dTransform> {
public:
    explicit FilamentGizmoSystem(GizmoParts parts);
    ~FilamentGizmoSystem() override = default;

    // [§3.10, D70; DV-43] A CÓPIA do ViewportConfig (o tamanho da view, para o
    // raio). O gizmo possui a sua (Pedro: "a posse vá para os systems");
    // entregue pela tarefa de setup da SceneThread (Fase 5, item 5).
    void setViewportConfig(std::unique_ptr<ViewportConfig> viewport) { m_viewportConfig = std::move(viewport); }

protected:
    int createPart(const Asset3dData& data, const std::vector<std::unique_ptr<MaterialData>>& materials) override;
    glm::vec2 viewportSize() const override;

private:
    std::unique_ptr<ViewportConfig> m_viewportConfig;   // [DV-43] possuída
};

} // namespace lite
