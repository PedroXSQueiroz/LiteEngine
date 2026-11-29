#include <core/scene/config/ViewportConfig.h>

namespace lite {

ViewportConfig::ViewportConfig(EngineThread* owner, int width, int height)
    : EngineThreadBounded(owner)
    , m_width(width)
    , m_height(height) {}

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
    m_width = changed.m_width;
    m_height = changed.m_height;
}

} // namespace lite
