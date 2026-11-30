#include <core/input/InputContext.h>

#include <algorithm>

namespace lite {

InputContext::InputContext(EngineThread* owner, int priority)
    : EngineThreadBounded(owner)
    , m_priority(priority) {}

InputContext::InputContext(const InputContext& original, CopyTag tag)
    : EngineThreadBounded(original, tag)
    , m_priority(original.m_priority)
    , m_consumes(original.m_consumes)
{
    for (const std::unique_ptr<InputBinding>& binding : original.m_bindings) {
        m_bindings.emplace_back(static_cast<InputBinding*>(binding->copy().release()));
    }
    rebuildLookup();
}

// [D58; DV-55] Os acessores verificam o acesso em Debug (LITE_CHECK_ACCESS).
void InputContext::addBinding(std::unique_ptr<InputBinding> binding) {
    LITE_CHECK_ACCESS();
    if (!binding) return;
    binding->m_context = this;
    m_bindings.push_back(std::move(binding));
    rebuildLookup();
}

bool InputContext::removeBinding(int id) {
    LITE_CHECK_ACCESS();
    const auto removed = std::erase_if(m_bindings, [id](const std::unique_ptr<InputBinding>& binding) {
        return binding->getId() == id;
    });
    if (removed == 0) return false;
    rebuildLookup();
    return true;
}

void InputContext::findBindings(INPUT_KEYS key, uint8_t heldModifiers, std::vector<InputBinding*>& out) const {
    LITE_CHECK_ACCESS();
    // O bind casa se os modificadores dele estão pressionados: cada subconjunto
    // dos pressionados é uma chave da tabela.
    for (uint8_t modifiers = 0; modifiers <= (MODIFIER_CTRL | MODIFIER_SHIFT | MODIFIER_ALT); ++modifiers) {
        if ((modifiers & ~heldModifiers) != 0) continue;
        auto found = m_keyLookup.find(lookupKey(static_cast<uint16_t>(key), modifiers));
        if (found != m_keyLookup.end()) out.insert(out.end(), found->second.begin(), found->second.end());
    }
}

void InputContext::findBindings(INPUT_ANALOGS axis, uint8_t heldModifiers, std::vector<InputBinding*>& out) const {
    LITE_CHECK_ACCESS();
    for (uint8_t modifiers = 0; modifiers <= (MODIFIER_CTRL | MODIFIER_SHIFT | MODIFIER_ALT); ++modifiers) {
        if ((modifiers & ~heldModifiers) != 0) continue;
        auto found = m_axisLookup.find(lookupKey(static_cast<uint16_t>(axis), modifiers));
        if (found != m_axisLookup.end()) out.insert(out.end(), found->second.begin(), found->second.end());
    }
}

std::unique_ptr<EngineThreadBounded> InputContext::copy() const {
    return std::unique_ptr<EngineThreadBounded>(new InputContext(*this, CopyTag{}));
}

void InputContext::applyChanges(const EngineThreadBounded& src, const FlushAccess&) {
    // O handle liga a cópia ao original: ela saiu do copy() desta classe.
    const auto& changed = static_cast<const InputContext&>(src);
    m_priority = changed.m_priority;
    m_consumes = changed.m_consumes;

    // [§3.12] A tabela de busca é refeita no applyChanges.
    rebuildLookup();
}

void InputContext::rebuildLookup() {
    m_keyLookup.clear();
    m_axisLookup.clear();
    m_rawBindings.clear();
    for (const std::unique_ptr<InputBinding>& binding : m_bindings) {
        if (binding->isRaw()) {
            m_rawBindings.push_back(binding.get());
        } else if (binding->isAxis()) {
            m_axisLookup[lookupKey(static_cast<uint16_t>(binding->getAxis()), binding->getModifiers())].push_back(binding.get());
        } else {
            m_keyLookup[lookupKey(static_cast<uint16_t>(binding->getKey()), binding->getModifiers())].push_back(binding.get());
        }
    }
}

uint32_t InputContext::lookupKey(uint16_t input, uint8_t modifiers) {
    return (static_cast<uint32_t>(input) << 8) | modifiers;
}

} // namespace lite
