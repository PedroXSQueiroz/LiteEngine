#pragma once

#include <memory>

#include <glm/glm.hpp>

#include <core/input/InputEnums.h>
#include <core/threading/EngineThreadBounded.h>

namespace lite {

// [DECISAO D48, §3.12; DV-38] O estado de uma ação: valor + fase. Objeto da
// ViewThread, possuído pela InputAction; o laço dos binds o atualiza.
class ActionState : public EngineThreadBounded {
public:
    // Original.
    explicit ActionState(EngineThread* owner);

    // [D58; DV-55] Os acessores verificam o acesso em Debug (LITE_CHECK_ACCESS).
    glm::vec2 getValue() const { LITE_CHECK_ACCESS(); return m_value; }
    INPUT_ACTION_PHASES getPhase() const { LITE_CHECK_ACCESS(); return m_phase; }
    void set(glm::vec2 value, INPUT_ACTION_PHASES phase) { LITE_CHECK_ACCESS(); m_value = value; m_phase = phase; }

    std::unique_ptr<EngineThreadBounded> copy() const override;
    void applyChanges(const EngineThreadBounded& src, const FlushAccess&) override;

protected:
    ActionState(const ActionState& original, CopyTag tag);

private:
    glm::vec2 m_value { 0.0f };
    INPUT_ACTION_PHASES m_phase = INPUT_ACTION_PHASES::NONE;
};

} // namespace lite
