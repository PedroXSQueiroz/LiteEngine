#pragma once

#include <memory>

#include <core/threading/EngineThreadBounded.h>

namespace lite {

// [DECISAO D38; DV-37] O tamanho do viewport como objeto de configuração, no
// lugar do resize. Esta é a parte agnóstica (Pedro, 2026-11-29: "Base no
// core"): o tamanho e a cópia, que só leva dados. O backend deriva dela e aplica
// o tamanho no applyChanges (FilamentViewportConfig: viewport da view e
// projeção da câmera).
// O original é do renderer (criado na tarefa de setup dele, D49), com o tamanho
// publicado pela ViewThread (D70). A SceneThread lê o tamanho numa cópia
// (picking e gizmo, D70), e a ViewThread comita o resize da janela numa cópia
// (§3.12).
class ViewportConfig : public EngineThreadBounded {
public:
    // Original.
    ViewportConfig(EngineThread* owner, int width, int height);

    // [D58; DV-55] Os acessores verificam o acesso em Debug (LITE_CHECK_ACCESS).
    int getWidth() const { LITE_CHECK_ACCESS(); return m_width; }
    int getHeight() const { LITE_CHECK_ACCESS(); return m_height; }
    void setSize(int width, int height) { LITE_CHECK_ACCESS(); m_width = width; m_height = height; }   // na cópia: transitório até o commit

    // A cópia é sempre deste tipo, só com o tamanho (R9, R19).
    std::unique_ptr<EngineThreadBounded> copy() const override;

    // Grava o tamanho da cópia. O backend sobrescreve para aplicá-lo.
    void applyChanges(const EngineThreadBounded& src, const FlushAccess& access) override;

protected:
    ViewportConfig(const ViewportConfig& original, CopyTag tag);

private:
    int m_width = 0;
    int m_height = 0;
};

} // namespace lite
