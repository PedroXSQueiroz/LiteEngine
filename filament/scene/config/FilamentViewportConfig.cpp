#include <filament/scene/config/FilamentViewportConfig.h>

#include <filament/View.h>
#include <filament/Viewport.h>

#include <filament/data/assets/FilamentCameraAsset3dInstance.h>

namespace lite {

FilamentViewportConfig::FilamentViewportConfig(EngineThread* owner, filament::View* view,
                                               FilamentCameraAsset3dInstance* camera, int width, int height)
    : ViewportConfig(owner, width, height)
    , m_view(view)
    , m_camera(camera)
{
    // O mesmo que o resize fazia.
    m_view->setViewport({0, 0, (uint32_t)getWidth(), (uint32_t)getHeight()});
    m_camera->setProjection(45.0f, float(getWidth()) / float(getHeight()), 0.1f, 2000.0f);
}

void FilamentViewportConfig::applyChanges(const EngineThreadBounded& src, const FlushAccess& access) {
    // A cópia é a do core (ViewportConfig::copy).
    const auto& changed = static_cast<const ViewportConfig&>(src);

    // [D37] Compara antes.
    if (getWidth() == changed.getWidth() && getHeight() == changed.getHeight()) return;

    ViewportConfig::applyChanges(src, access);

    // O mesmo que o resize fazia.
    m_view->setViewport({0, 0, (uint32_t)getWidth(), (uint32_t)getHeight()});
    m_camera->setProjection(45.0f, float(getWidth()) / float(getHeight()), 0.1f, 2000.0f);
}

} // namespace lite
