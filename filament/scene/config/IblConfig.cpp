#include <filament/scene/config/IblConfig.h>

#include <filament/Engine.h>
#include <filament/Scene.h>
#include <filament/IndirectLight.h>

#include <iostream>

namespace lite {

IblConfig::IblConfig(EngineThread* owner, filament::Engine* engine, filament::Scene* scene,
                     std::string path, float intensity)
    : EngineThreadBounded(owner)
    , m_path(std::move(path))
    , m_intensity(intensity)
    , m_engine(engine)
    , m_scene(scene)
{
    // O mesmo que o setIBL fazia.
    m_ibl = std::make_unique<FilamentIBL>(m_engine, m_scene);
    if (!m_ibl->load(m_path)) {
        std::cerr << "Warning: IBL failed to load from " << m_path << std::endl;
        m_ibl.reset();
    } else {
        m_scene->getIndirectLight()->setIntensity(m_intensity);
    }
}

IblConfig::IblConfig(const IblConfig& original, CopyTag tag)
    : EngineThreadBounded(original, tag)
    , m_path(original.m_path)
    , m_intensity(original.m_intensity) {}

std::unique_ptr<EngineThreadBounded> IblConfig::copy() const {
    return std::unique_ptr<EngineThreadBounded>(new IblConfig(*this, CopyTag{}));
}

void IblConfig::applyChanges(const EngineThreadBounded& src, const FlushAccess&) {
    // O handle liga a cópia ao original: ela saiu do copy() desta classe.
    const auto& changed = static_cast<const IblConfig&>(src);

    // [D37] Compara antes: recarregar o IBL é o trabalho pesado.
    if (m_path != changed.m_path) {
        m_path = changed.m_path;
        m_intensity = changed.m_intensity;

        m_ibl = std::make_unique<FilamentIBL>(m_engine, m_scene);
        if (!m_ibl->load(m_path)) {
            std::cerr << "Warning: IBL failed to load from " << m_path << std::endl;
            m_ibl.reset();
        } else {
            m_scene->getIndirectLight()->setIntensity(m_intensity);
        }
        return;
    }

    if (m_intensity != changed.m_intensity) {
        m_intensity = changed.m_intensity;
        if (m_ibl) {
            m_scene->getIndirectLight()->setIntensity(m_intensity);
        }
    }
}

} // namespace lite
