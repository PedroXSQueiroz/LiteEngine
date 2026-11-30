#pragma once

#include <memory>
#include <string>

#include <core/threading/EngineThreadBounded.h>
#include <filament/lightning/FilamentIBL.h>

namespace filament {
    class Engine;
    class Scene;
}

namespace lite {

// [DECISAO D38] O IBL da cena como objeto de configuração do renderer, no lugar
// do setIBL. O original é do renderer (criado na tarefa de setup dele, D49). O
// applyChanges reproduz o setIBL de antes: recarrega o IBL quando o caminho
// muda e ajusta a intensidade, comparando antes (D37).
class IblConfig : public EngineThreadBounded {
public:
    // Original: já carrega o IBL, como o setIBL fazia.
    IblConfig(EngineThread* owner, filament::Engine* engine, filament::Scene* scene,
              std::string path, float intensity);
    ~IblConfig() override = default;   // original: o FilamentIBL libera os recursos dele (render thread)

    // [D58; DV-55] Os acessores verificam o acesso em Debug (LITE_CHECK_ACCESS).
    const std::string& getPath() const { LITE_CHECK_ACCESS(); return m_path; }
    float getIntensity() const { LITE_CHECK_ACCESS(); return m_intensity; }
    void setPath(std::string path) { LITE_CHECK_ACCESS(); m_path = std::move(path); }   // na cópia: transitório até o commit
    void setIntensity(float intensity) { LITE_CHECK_ACCESS(); m_intensity = intensity; }

    std::unique_ptr<EngineThreadBounded> copy() const override;
    void applyChanges(const EngineThreadBounded& src, const FlushAccess&) override;

protected:
    // Cópia: só os valores; nada de Filament (R19).
    IblConfig(const IblConfig& original, CopyTag tag);

private:
    std::string m_path;
    float m_intensity = 0.0f;

    // Só no original.
    filament::Engine* m_engine = nullptr;
    filament::Scene* m_scene = nullptr;
    std::unique_ptr<FilamentIBL> m_ibl;
};

} // namespace lite
