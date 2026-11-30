#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>

#include <glm/glm.hpp>

#include <core/input/InputEnums.h>
#include <core/threading/EngineThreadBounded.h>
#include <core/threading/EventType.h>

namespace lite {

class EngineThread;
class InputContext;

// [DECISAO D48, §3.12; DV-38] Um bind. Ele guarda:
//   - a entrada: uma tecla, um eixo ou a entrada bruta do frame;
//   - os modificadores exigidos, o gatilho e os processadores;
//   - a ação que alimenta;
//   - o handler e a thread de destino (D42): quando o bind dispara, a
//     ViewThread faz o invoke do handler lá.
// Objeto da ViewThread, possuído pelo InputContext.
class InputBinding : public EngineThreadBounded {
public:
    using Handler = std::function<void(const EventType&)>;

    // Tecla ou botão do mouse: o valor bruto é 1 pressionada e 0 solta.
    InputBinding(EngineThread* owner, INPUT_KEYS key, int actionId, Handler handler, EngineThread* target);
    // Eixo: no MOUSE, o valor bruto é o delta da posição no frame.
    InputBinding(EngineThread* owner, INPUT_ANALOGS axis, int actionId, Handler handler, EngineThread* target);
    // Bruto, sem tecla: recebe a entrada inteira do frame (RawInputEvent), como
    // o sendInputEvent da UI (§3.12).
    InputBinding(EngineThread* owner, Handler handler, EngineThread* target);

    // [D58; DV-55] Os acessores verificam o acesso em Debug (LITE_CHECK_ACCESS).
    bool isRaw() const { LITE_CHECK_ACCESS(); return m_source == Source::RAW; }
    bool isAxis() const { LITE_CHECK_ACCESS(); return m_source == Source::AXIS; }
    INPUT_KEYS getKey() const { LITE_CHECK_ACCESS(); return m_key; }
    INPUT_ANALOGS getAxis() const { LITE_CHECK_ACCESS(); return m_axis; }
    int getActionId() const { LITE_CHECK_ACCESS(); return m_actionId; }
    const Handler& getHandler() const { LITE_CHECK_ACCESS(); return m_handler; }
    EngineThread* getTarget() const { LITE_CHECK_ACCESS(); return m_target; }

    // Configuração: no original, antes de entrar no contexto; depois, pela cópia
    // e o commit (o applyChanges refaz a tabela do contexto).
    void setModifiers(uint8_t modifiers) { LITE_CHECK_ACCESS(); m_modifiers = modifiers; }
    uint8_t getModifiers() const { LITE_CHECK_ACCESS(); return m_modifiers; }
    void setTrigger(INPUT_TRIGGERS trigger) { LITE_CHECK_ACCESS(); m_trigger = trigger; }
    std::optional<INPUT_TRIGGERS> getTrigger() const { LITE_CHECK_ACCESS(); return m_trigger; }
    void setNegate(bool negate) { LITE_CHECK_ACCESS(); m_negate = negate; }
    void setScale(glm::vec2 scale) { LITE_CHECK_ACCESS(); m_scale = scale; }
    void setDeadZone(float deadZone) { LITE_CHECK_ACCESS(); m_deadZone = deadZone; }

    // [§3.12, laço, passo 4] Processa o valor bruto (dead zone, negar, escalar)
    // e avalia o gatilho. `phase` recebe a fase da ação. Devolve true quando o
    // bind dispara. Só na dona: é o laço da ViewThread.
    bool evaluate(glm::vec2 rawValue, glm::vec2& value, INPUT_ACTION_PHASES& phase);

    std::unique_ptr<EngineThreadBounded> copy() const override;
    void applyChanges(const EngineThreadBounded& src, const FlushAccess&) override;

protected:
    InputBinding(const InputBinding& original, CopyTag tag);

private:
    friend class InputContext;   // liga o dono (m_context) quando o bind entra no contexto

    enum class Source : uint8_t { KEY, AXIS, RAW };

    Source m_source = Source::RAW;
    INPUT_KEYS m_key = INPUT_KEYS::KEY_UNKNOWN;
    INPUT_ANALOGS m_axis = INPUT_ANALOGS::MOUSE;
    uint8_t m_modifiers = MODIFIER_NONE;
    std::optional<INPUT_TRIGGERS> m_trigger;   // sem gatilho: dispara enquanto o valor não é zero
    bool m_negate = false;
    glm::vec2 m_scale { 1.0f };
    float m_deadZone = 0.0f;
    int m_actionId = -1;
    Handler m_handler;
    EngineThread* m_target = nullptr;

    // Só no original.
    InputContext* m_context = nullptr;   // o dono; o applyChanges refaz a tabela dele
    bool m_wasActuated = false;          // estado do laço: o valor não era zero no frame anterior
};

} // namespace lite
