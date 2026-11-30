#include <core/view/ViewThread.h>

#include <algorithm>
#include <cassert>
#include <chrono>

#include <core/input/InputActionEvent.h>
#include <core/input/RawInputEvent.h>

namespace lite {

ViewThread::ViewThread(std::unique_ptr<View> view)
    : ManagedEngineThread("view")
    , m_view(std::move(view))
    , m_quitFuture(m_quitPromise.get_future()) {}

void ViewThread::waitForQuitRequest() {
    m_quitFuture.wait();
}

void ViewThread::addAction(std::unique_ptr<InputAction> action) {
    assert(isOwnerThread() && "addAction fora da ViewThread");
    if (action) m_actions.push_back(std::move(action));
}

void ViewThread::pushContext(std::unique_ptr<InputContext> context) {
    assert(isOwnerThread() && "pushContext fora da ViewThread");
    if (!context) return;
    m_contexts.push_back(std::move(context));
    // Da maior prioridade para a menor; no empate, quem entrou antes fica acima.
    std::stable_sort(m_contexts.begin(), m_contexts.end(),
        [](const std::unique_ptr<InputContext>& a, const std::unique_ptr<InputContext>& b) {
            return a->getPriority() > b->getPriority();
        });
}

bool ViewThread::setup() {
    // [D47] A janela nasce nesta thread, e as mensagens dela chegam aqui.
    if (!m_view || !m_view->Init()) return false;

    // [D70] Publicados antes do ready.
    m_nativeWindow = m_view->getNativeWindow();
    const glm::vec2 dimensions = m_view->getDimensions();
    m_width = static_cast<int>(dimensions.x);
    m_height = static_cast<int>(dimensions.y);
    return true;
}

void ViewThread::update(float /*dt*/) {
    InputEvent frame;
    bool quit = false;
    std::optional<glm::ivec2> resized;
    m_view->PollEvents(frame, quit, resized);

    // [§3.3] A main faz a descida.
    if (quit && !m_quitRequested.exchange(true)) m_quitPromise.set_value();

    if (resized) m_pendingSize = resized;
    updateViewport();

    processInput(frame);

    // [D43] O lote do update (o resize).
    sendQueuedCommits();
}

void ViewThread::finalizeDeletion(const std::vector<int>& ids) {
    // [D25, D69] Passo 2 do flush: os binds marcados no flush anterior saem. O
    // ActionState sai com a ação que o possui.
    for (int id : ids) {
        std::erase_if(m_actions, [id](const std::unique_ptr<InputAction>& action) { return action->getId() == id; });
        std::erase_if(m_contexts, [id](const std::unique_ptr<InputContext>& context) { return context->getId() == id; });
        for (const std::unique_ptr<InputContext>& context : m_contexts) context->removeBinding(id);
    }
}

void ViewThread::cleanup() {
    // Os binds morrem na própria thread, antes da janela.
    m_contexts.clear();
    m_actions.clear();
    m_viewportCopy.reset();
    if (m_view) m_view->Shutdown();
}

void ViewThread::updateViewport() {
    // [§3.3] A cópia do ViewportConfig vem depois do start, sem esperar: o find
    // sai no primeiro update, e o future é olhado a cada update até chegar.
    if (!m_viewportFindDone && m_viewportOwner) {
        if (!m_viewportFind.valid()) {
            FindCommand command;   // sem filtro de Scene (§3.7)
            command.match = [](EngineThreadBounded* object) {
                // [R5] isDeleted() primeiro.
                return !object->isDeleted() && dynamic_cast<ViewportConfig*>(object) != nullptr;
            };
            command.promise = std::make_shared<std::promise<CopyList>>();
            m_viewportFind = command.promise->get_future();
            m_viewportOwner->enqueue(std::move(command));
        } else if (m_viewportFind.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            m_viewportFindDone = true;
            try {
                CopyList copies = m_viewportFind.get();
                for (std::unique_ptr<EngineThreadBounded>& copy : copies) {
                    if (auto* viewport = dynamic_cast<ViewportConfig*>(copy.get())) {
                        copy.release();
                        m_viewportCopy.reset(viewport);
                        break;
                    }
                }
            } catch (const std::future_error&) {
                // [D54] O renderer parou e a promise foi quebrada: sem cópia, sem resize.
            }
        }
    }

    // O resize que chegou antes da cópia fica guardado e vai quando ela chegar.
    if (m_viewportCopy && m_pendingSize) {
        m_viewportCopy->setSize(m_pendingSize->x, m_pendingSize->y);
        queueCommit(*m_viewportCopy);
        m_pendingSize.reset();
    }
}

void ViewThread::processInput(const InputEvent& frame) {
    // [§3.12, laço, passo 1] A tradução já veio da View (o SdlInputTranslator).

    // Passo 2: o estado bruto, atual e anterior.
    m_previousPressedKeys = m_pressedKeys;
    m_previousPointer = m_pointer;
    for (const auto& [key, state] : frame.keys) {
        if (state == INPUT_KEY_STATES::DOWN || state == INPUT_KEY_STATES::PRESSED) m_pressedKeys.insert(key);
        else if (state == INPUT_KEY_STATES::UP) m_pressedKeys.erase(key);
    }
    if (auto pointer = frame.analogs.find(INPUT_ANALOGS::MOUSE); pointer != frame.analogs.end()) {
        m_pointer = pointer->second;
    }

    // As teclas a avaliar: as pressionadas e as que soltaram neste frame.
    std::vector<INPUT_KEYS> keys(m_pressedKeys.begin(), m_pressedKeys.end());
    for (INPUT_KEYS key : m_previousPressedKeys) {
        if (!m_pressedKeys.contains(key)) keys.push_back(key);
    }

    const uint8_t held = heldModifiers();
    const bool hasInput = !frame.keys.empty() || !frame.analogs.empty();

    // A prioridade pode ter mudado por commit.
    std::stable_sort(m_contexts.begin(), m_contexts.end(),
        [](const std::unique_ptr<InputContext>& a, const std::unique_ptr<InputContext>& b) {
            return a->getPriority() > b->getPriority();
        });

    // Passo 3: a pilha, do topo para baixo. Um contexto que consome tira dos de
    // baixo a tecla ou o ponteiro que casou nele. O bind bruto não é consumido.
    std::unordered_set<INPUT_KEYS> consumedKeys;
    bool pointerConsumed = false;
    std::vector<InputBinding*> matched;
    for (const std::unique_ptr<InputContext>& context : m_contexts) {
        if (hasInput) {
            for (InputBinding* binding : context->getRawBindings()) {
                // [DV-51] Na descida, o destino que já parou não recebe o invoke.
                if (!binding->getTarget() || !binding->getTarget()->isAcceptingCommands()) continue;
                auto event = std::make_shared<RawInputEvent>();
                event->input = frame;
                binding->getTarget()->invoke(binding->getHandler(), event);
            }
        }

        for (INPUT_KEYS key : keys) {
            if (consumedKeys.contains(key)) continue;
            matched.clear();
            context->findBindings(key, held, matched);
            const glm::vec2 rawValue(m_pressedKeys.contains(key) ? 1.0f : 0.0f, 0.0f);
            for (InputBinding* binding : matched) runBinding(*binding, rawValue);
            if (context->consumes() && !matched.empty()) consumedKeys.insert(key);
        }

        if (!pointerConsumed) {
            matched.clear();
            context->findBindings(INPUT_ANALOGS::MOUSE, held, matched);
            for (InputBinding* binding : matched) runBinding(*binding, m_pointer - m_previousPointer);
            if (context->consumes() && !matched.empty()) pointerConsumed = true;
        }
    }
}

void ViewThread::runBinding(InputBinding& binding, glm::vec2 rawValue) {
    // [§3.12, laço, passo 4] Processa → avalia o gatilho → invoke na thread de destino.
    glm::vec2 value;
    INPUT_ACTION_PHASES phase;
    const bool fires = binding.evaluate(rawValue, value, phase);

    // A ação guarda o valor e a fase. Botão e eixo 1D só usam o x.
    if (auto* action = dynamic_cast<InputAction*>(findObject(binding.getActionId()))) {
        if (action->getType() != INPUT_ACTION_TYPES::AXIS_2D) value.y = 0.0f;
        if (ActionState* state = action->getState()) state->set(value, phase);
    }

    // [DV-51] Na descida, o destino que já parou não recebe o invoke.
    if (!fires || !binding.getTarget() || !binding.getTarget()->isAcceptingCommands()) return;

    auto event = std::make_shared<InputActionEvent>();
    event->value = value;
    event->phase = phase;
    event->pointer = m_pointer;
    event->pressedKeys = m_pressedKeys;
    binding.getTarget()->invoke(binding.getHandler(), event);
}

uint8_t ViewThread::heldModifiers() const {
    uint8_t modifiers = MODIFIER_NONE;
    if (m_pressedKeys.contains(INPUT_KEYS::KEY_LCTRL) || m_pressedKeys.contains(INPUT_KEYS::KEY_RCTRL))   modifiers |= MODIFIER_CTRL;
    if (m_pressedKeys.contains(INPUT_KEYS::KEY_LSHIFT) || m_pressedKeys.contains(INPUT_KEYS::KEY_RSHIFT)) modifiers |= MODIFIER_SHIFT;
    if (m_pressedKeys.contains(INPUT_KEYS::KEY_LALT) || m_pressedKeys.contains(INPUT_KEYS::KEY_RALT))     modifiers |= MODIFIER_ALT;
    return modifiers;
}

} // namespace lite
