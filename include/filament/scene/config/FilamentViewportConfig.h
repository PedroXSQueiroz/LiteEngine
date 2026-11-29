#pragma once

#include <core/scene/config/ViewportConfig.h>

namespace filament {
    class View;
}

namespace lite {

class FilamentCameraAsset3dInstance;

// [DECISAO D38; DV-37] A parte Filament do ViewportConfig (Pedro, 2026-11-29:
// "Base no core"; antes, esta classe se chamava ViewportConfig e guardava o
// tamanho). O applyChanges reproduz o resize de antes: viewport da view da cena
// e projeção da câmera (D37). A cópia é a do core, só com o tamanho (R19).
class FilamentViewportConfig : public ViewportConfig {
public:
    // Original: já aplica o tamanho, como o resize fazia.
    FilamentViewportConfig(EngineThread* owner, filament::View* view, FilamentCameraAsset3dInstance* camera,
                           int width, int height);

    void applyChanges(const EngineThreadBounded& src, const FlushAccess& access) override;

private:
    filament::View* m_view = nullptr;
    FilamentCameraAsset3dInstance* m_camera = nullptr;
};

} // namespace lite
