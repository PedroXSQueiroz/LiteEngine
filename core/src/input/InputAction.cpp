#include <core/input/InputAction.h>

namespace lite {

InputAction::InputAction(EngineThread* owner, INPUT_ACTION_TYPES type)
    : EngineThreadBounded(owner)
    , m_type(type)
    , m_state(std::make_unique<ActionState>(owner)) {}

InputAction::InputAction(const InputAction& original, CopyTag tag)
    : EngineThreadBounded(original, tag)
    , m_type(original.m_type)
{
    if (original.m_state) {
        m_state.reset(static_cast<ActionState*>(original.m_state->copy().release()));
    }
}

std::unique_ptr<EngineThreadBounded> InputAction::copy() const {
    return std::unique_ptr<EngineThreadBounded>(new InputAction(*this, CopyTag{}));
}

void InputAction::applyChanges(const EngineThreadBounded& src, const FlushAccess&) {
    // O handle liga a cópia ao original: ela saiu do copy() desta classe.
    const auto& changed = static_cast<const InputAction&>(src);
    m_type = changed.m_type;
}

} // namespace lite
