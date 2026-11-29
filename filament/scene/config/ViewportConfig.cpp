#include <filament/scene/config/ViewportConfig.h>

#include <filament/View.h>
#include <filament/Viewport.h>

#include <filament/data/assets/FilamentCameraAsset3dInstance.h>

namespace lite {

ViewportConfig::ViewportConfig(EngineThread* owner, filament::View* view, FilamentCameraAsset3dInstance* camera,
                               int width, int height)
    : EngineThreadBounded(owner)
    , m_width(width)
    , m_height(height)
    , m_view(view)
    , m_camera(camera)
{
    // O mesmo que o resize fazia.
    m_view->setViewport({0, 0, (uint32_t)m_width, (uint32_t)m_height});
    m_camera->setProjection(45.0f, float(m_width) / float(m_height), 0.1f, 2000.0f);
}

ViewportConfig::ViewportConfig(const ViewportConfig& original, CopyTag tag)
    : EngineThreadBounded(original, tag)
    , m_width(original.m_width)
    , m_height(original.m_height) {}

std::unique_ptr<EngineThreadBounded> ViewportConfig::copy() const {
    return std::unique_ptr<EngineThreadBounded>(new ViewportConfig(*this, CopyTag{}));
}

void ViewportConfig::applyChanges(const EngineThreadBounded& src, const FlushAccess&) {
    // O handle liga a cópia ao original: ela saiu do copy() desta classe.
    const auto& changed = static_cast<const ViewportConfig&>(src);

    // [D37] Compara antes.
    if (m_width == changed.m_width && m_height == changed.m_height) return;

    m_width = changed.m_width;
    m_height = changed.m_height;

    // O mesmo que o resize fazia.
    m_view->setViewport({0, 0, (uint32_t)m_width, (uint32_t)m_height});
    m_camera->setProjection(45.0f, float(m_width) / float(m_height), 0.1f, 2000.0f);
}

} // namespace lite
