#include <core/input/ActionState.h>

namespace lite {

ActionState::ActionState(EngineThread* owner)
    : EngineThreadBounded(owner) {}

ActionState::ActionState(const ActionState& original, CopyTag tag)
    : EngineThreadBounded(original, tag)
    , m_value(original.m_value)
    , m_phase(original.m_phase) {}

std::unique_ptr<EngineThreadBounded> ActionState::copy() const {
    return std::unique_ptr<EngineThreadBounded>(new ActionState(*this, CopyTag{}));
}

void ActionState::applyChanges(const EngineThreadBounded& src, const FlushAccess&) {
    // O handle liga a cópia ao original: ela saiu do copy() desta classe.
    const auto& changed = static_cast<const ActionState&>(src);
    m_value = changed.m_value;
    m_phase = changed.m_phase;
}

} // namespace lite
