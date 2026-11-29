#include <core/input/InputBinding.h>

#include <core/input/InputContext.h>

namespace lite {

InputBinding::InputBinding(EngineThread* owner, INPUT_KEYS key, int actionId, Handler handler, EngineThread* target)
    : EngineThreadBounded(owner)
    , m_source(Source::KEY)
    , m_key(key)
    , m_actionId(actionId)
    , m_handler(std::move(handler))
    , m_target(target) {}

InputBinding::InputBinding(EngineThread* owner, INPUT_ANALOGS axis, int actionId, Handler handler, EngineThread* target)
    : EngineThreadBounded(owner)
    , m_source(Source::AXIS)
    , m_axis(axis)
    , m_actionId(actionId)
    , m_handler(std::move(handler))
    , m_target(target) {}

InputBinding::InputBinding(EngineThread* owner, Handler handler, EngineThread* target)
    : EngineThreadBounded(owner)
    , m_source(Source::RAW)
    , m_handler(std::move(handler))
    , m_target(target) {}

InputBinding::InputBinding(const InputBinding& original, CopyTag tag)
    : EngineThreadBounded(original, tag)
    , m_source(original.m_source)
    , m_key(original.m_key)
    , m_axis(original.m_axis)
    , m_modifiers(original.m_modifiers)
    , m_trigger(original.m_trigger)
    , m_negate(original.m_negate)
    , m_scale(original.m_scale)
    , m_deadZone(original.m_deadZone)
    , m_actionId(original.m_actionId)
    , m_handler(original.m_handler)
    , m_target(original.m_target) {}

bool InputBinding::evaluate(glm::vec2 rawValue, glm::vec2& value, INPUT_ACTION_PHASES& phase) {
    // Processadores, nesta ordem: dead zone, negar, escalar.
    value = rawValue;
    if (glm::length(value) < m_deadZone) value = glm::vec2(0.0f);
    if (m_negate) value = -value;
    value *= m_scale;

    const bool actuated = value != glm::vec2(0.0f);
    const bool wasActuated = m_wasActuated;
    m_wasActuated = actuated;

    bool fires = false;
    if (!m_trigger) {
        // Contínuo: dispara em todo frame em que o valor não é zero.
        if (actuated)         { phase = INPUT_ACTION_PHASES::TRIGGERED; fires = true; }
        else if (wasActuated) { phase = INPUT_ACTION_PHASES::COMPLETED; }
        else                  { phase = INPUT_ACTION_PHASES::NONE; }
    } else if (*m_trigger == INPUT_TRIGGERS::PRESSED) {
        if (actuated && !wasActuated) { phase = INPUT_ACTION_PHASES::TRIGGERED; fires = true; }
        else if (actuated)            { phase = INPUT_ACTION_PHASES::ONGOING; }
        else if (wasActuated)         { phase = INPUT_ACTION_PHASES::COMPLETED; }
        else                          { phase = INPUT_ACTION_PHASES::NONE; }
    } else {
        // RELEASED
        if (actuated && !wasActuated) { phase = INPUT_ACTION_PHASES::STARTED; }
        else if (actuated)            { phase = INPUT_ACTION_PHASES::ONGOING; }
        else if (wasActuated)         { phase = INPUT_ACTION_PHASES::TRIGGERED; fires = true; }
        else                          { phase = INPUT_ACTION_PHASES::NONE; }
    }
    return fires;
}

std::unique_ptr<EngineThreadBounded> InputBinding::copy() const {
    return std::unique_ptr<EngineThreadBounded>(new InputBinding(*this, CopyTag{}));
}

void InputBinding::applyChanges(const EngineThreadBounded& src, const FlushAccess&) {
    // O handle liga a cópia ao original: ela saiu do copy() desta classe.
    const auto& changed = static_cast<const InputBinding&>(src);

    // [R18] A tabela só é refeita se a chave de busca mudou.
    const bool lookupChanged = m_source != changed.m_source || m_key != changed.m_key
                            || m_axis != changed.m_axis || m_modifiers != changed.m_modifiers;

    m_source = changed.m_source;
    m_key = changed.m_key;
    m_axis = changed.m_axis;
    m_modifiers = changed.m_modifiers;
    m_trigger = changed.m_trigger;
    m_negate = changed.m_negate;
    m_scale = changed.m_scale;
    m_deadZone = changed.m_deadZone;
    m_actionId = changed.m_actionId;
    m_handler = changed.m_handler;
    m_target = changed.m_target;

    // [§3.12] A tabela de busca do contexto é refeita no applyChanges.
    if (lookupChanged && m_context) m_context->rebuildLookup();
}

} // namespace lite
