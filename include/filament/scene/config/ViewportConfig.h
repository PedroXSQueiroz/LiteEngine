#pragma once

#include <memory>

#include <core/threading/EngineThreadBounded.h>

namespace filament {
    class View;
}

namespace lite {

class FilamentCameraAsset3dInstance;

// [DECISAO D38] O tamanho do viewport como objeto de configuração do renderer,
// no lugar do resize. O original é do renderer (criado na tarefa de setup dele,
// D49), com o tamanho publicado pela ViewThread (D70). O applyChanges reproduz
// o resize de antes: viewport da view da cena e projeção da câmera (D37). A
// SceneThread lê o tamanho numa cópia (picking e gizmo, D70); a ViewThread
// comita o resize da janela numa cópia (§3.12).
class ViewportConfig : public EngineThreadBounded {
public:
    // Original: já aplica o tamanho, como o resize fazia.
    ViewportConfig(EngineThread* owner, filament::View* view, FilamentCameraAsset3dInstance* camera,
                   int width, int height);

    int getWidth() const { return m_width; }
    int getHeight() const { return m_height; }
    void setSize(int width, int height) { m_width = width; m_height = height; }   // na cópia: transitório até o commit

    std::unique_ptr<EngineThreadBounded> copy() const override;
    void applyChanges(const EngineThreadBounded& src, const FlushAccess&) override;

protected:
    // Cópia: só o tamanho; nada de Filament (R19).
    ViewportConfig(const ViewportConfig& original, CopyTag tag);

private:
    int m_width = 0;
    int m_height = 0;

    // Só no original.
    filament::View* m_view = nullptr;
    FilamentCameraAsset3dInstance* m_camera = nullptr;
};

} // namespace lite
