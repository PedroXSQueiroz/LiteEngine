#pragma once

#include <memory>

#include <glm/glm.hpp>
#include <utils/Entity.h>

#include <core/threading/EngineThreadBounded.h>

namespace filament {
    class Engine;
    class Scene;
}

namespace lite {

// [DECISAO D38] A luz direcional da cena como objeto de configuração do
// renderer, no lugar do addDirectionalLight. O original é do renderer (criado
// na tarefa de setup dele, D49) e já cria a luz, como o addDirectionalLight
// fazia. O applyChanges compara cada valor e atualiza a luz (D37).
class DirectionalLightConfig : public EngineThreadBounded {
public:
    DirectionalLightConfig(EngineThread* owner, filament::Engine* engine, filament::Scene* scene,
                           const glm::vec3& color, float intensity,
                           const glm::vec3& direction, bool castShadows);
    ~DirectionalLightConfig() override;   // original: destrói a entidade da luz (render thread)

    // [D58; DV-55] Os acessores verificam o acesso em Debug (LITE_CHECK_ACCESS).
    const glm::vec3& getColor() const { LITE_CHECK_ACCESS(); return m_color; }
    float getIntensity() const { LITE_CHECK_ACCESS(); return m_intensity; }
    const glm::vec3& getDirection() const { LITE_CHECK_ACCESS(); return m_direction; }
    bool getCastShadows() const { LITE_CHECK_ACCESS(); return m_castShadows; }

    // Na cópia: transitórios até o commit.
    void setColor(const glm::vec3& color) { LITE_CHECK_ACCESS(); m_color = color; }
    void setIntensity(float intensity) { LITE_CHECK_ACCESS(); m_intensity = intensity; }
    void setDirection(const glm::vec3& direction) { LITE_CHECK_ACCESS(); m_direction = direction; }
    void setCastShadows(bool castShadows) { LITE_CHECK_ACCESS(); m_castShadows = castShadows; }

    std::unique_ptr<EngineThreadBounded> copy() const override;
    void applyChanges(const EngineThreadBounded& src, const FlushAccess&) override;

protected:
    // Cópia: só os valores; nada de Filament (R19).
    DirectionalLightConfig(const DirectionalLightConfig& original, CopyTag tag);

private:
    glm::vec3 m_color = glm::vec3(1.0f);
    float m_intensity = 0.0f;
    glm::vec3 m_direction = glm::vec3(0.0f, -1.0f, 0.0f);
    bool m_castShadows = false;

    // Só no original.
    filament::Engine* m_engine = nullptr;
    utils::Entity m_lightEntity;
};

} // namespace lite
