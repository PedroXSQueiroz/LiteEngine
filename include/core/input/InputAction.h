#pragma once

#include <memory>

#include <core/input/ActionState.h>
#include <core/input/InputEnums.h>
#include <core/threading/EngineThreadBounded.h>

namespace lite {

// [DECISAO D48, §3.12; DV-38] Uma ação: o tipo (Button, Axis1D ou Axis2D) e o
// estado. Os bindings a alimentam pelo id. Objeto da ViewThread, que a possui.
class InputAction : public EngineThreadBounded {
public:
    // Original: o estado nasce junto, na mesma thread.
    InputAction(EngineThread* owner, INPUT_ACTION_TYPES type);

    // [D58; DV-55] Os acessores verificam o acesso em Debug (LITE_CHECK_ACCESS).
    INPUT_ACTION_TYPES getType() const { LITE_CHECK_ACCESS(); return m_type; }
    ActionState* getState() { LITE_CHECK_ACCESS(); return m_state.get(); }
    const ActionState* getState() const { LITE_CHECK_ACCESS(); return m_state.get(); }

    // A cópia leva a cópia do estado.
    std::unique_ptr<EngineThreadBounded> copy() const override;
    // [D50] Só o local: o tipo. O estado é objeto próprio.
    void applyChanges(const EngineThreadBounded& src, const FlushAccess&) override;

protected:
    InputAction(const InputAction& original, CopyTag tag);

private:
    INPUT_ACTION_TYPES m_type = INPUT_ACTION_TYPES::BUTTON;
    std::unique_ptr<ActionState> m_state;
};

} // namespace lite
