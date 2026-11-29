#include <filament/scene/config/DirectionalLightConfig.h>

#include <filament/Engine.h>
#include <filament/Scene.h>
#include <filament/LightManager.h>
#include <utils/EntityManager.h>

namespace lite {

DirectionalLightConfig::DirectionalLightConfig(EngineThread* owner, filament::Engine* engine, filament::Scene* scene,
                                               const glm::vec3& color, float intensity,
                                               const glm::vec3& direction, bool castShadows)
    : EngineThreadBounded(owner)
    , m_color(color)
    , m_intensity(intensity)
    , m_direction(direction)
    , m_castShadows(castShadows)
    , m_engine(engine)
{
    // O mesmo que o addDirectionalLight fazia.
    m_lightEntity = utils::EntityManager::get().create();
    filament::LightManager::Builder(filament::LightManager::Type::SUN)
        .color({m_color.r, m_color.g, m_color.b})
        .intensity(m_intensity)
        .direction({m_direction.x, m_direction.y, m_direction.z})
        .castShadows(m_castShadows)
        .build(*m_engine, m_lightEntity);
    scene->addEntity(m_lightEntity);
}

DirectionalLightConfig::~DirectionalLightConfig() {
    // Original: libera a luz, como o cleanup do renderer fazia. Cópia: nada (R9).
    if (m_engine && !m_lightEntity.isNull()) {
        m_engine->destroy(m_lightEntity);
    }
}

DirectionalLightConfig::DirectionalLightConfig(const DirectionalLightConfig& original, CopyTag tag)
    : EngineThreadBounded(original, tag)
    , m_color(original.m_color)
    , m_intensity(original.m_intensity)
    , m_direction(original.m_direction)
    , m_castShadows(original.m_castShadows) {}

std::unique_ptr<EngineThreadBounded> DirectionalLightConfig::copy() const {
    return std::unique_ptr<EngineThreadBounded>(new DirectionalLightConfig(*this, CopyTag{}));
}

void DirectionalLightConfig::applyChanges(const EngineThreadBounded& src, const FlushAccess&) {
    // O handle liga a cópia ao original: ela saiu do copy() desta classe.
    const auto& changed = static_cast<const DirectionalLightConfig&>(src);

    auto& lightManager = m_engine->getLightManager();
    auto instance = lightManager.getInstance(m_lightEntity);
    if (!instance) return;

    // [D37] Compara antes de cada valor.
    if (m_color != changed.m_color) {
        m_color = changed.m_color;
        lightManager.setColor(instance, {m_color.r, m_color.g, m_color.b});
    }
    if (m_intensity != changed.m_intensity) {
        m_intensity = changed.m_intensity;
        lightManager.setIntensity(instance, m_intensity);
    }
    if (m_direction != changed.m_direction) {
        m_direction = changed.m_direction;
        lightManager.setDirection(instance, {m_direction.x, m_direction.y, m_direction.z});
    }
    if (m_castShadows != changed.m_castShadows) {
        m_castShadows = changed.m_castShadows;
        lightManager.setShadowCaster(instance, m_castShadows);
    }
}

} // namespace lite
