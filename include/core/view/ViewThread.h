#pragma once

#include <atomic>
#include <cstdint>
#include <future>
#include <memory>
#include <optional>
#include <unordered_set>
#include <vector>

#include <glm/glm.hpp>

#include <core/input/InputAction.h>
#include <core/input/InputContext.h>
#include <core/input/InputEvent.h>
#include <core/scene/config/ViewportConfig.h>
#include <core/threading/EngineThread.h>
#include <core/view/View.h>

namespace lite {

// [DECISAO D47, D70; DV-36] A thread da janela e da entrada (Pedro, 2026-11-29:
// "No core, pela View"). Fala com a janela só pela View:
//   - o setup a inicializa e publica o handle nativo e o tamanho antes do ready;
//   - o update roda o laço de eventos dela, os binds (§3.12) e o resize;
//   - o cleanup a encerra.
// Dona dos binds: as ações e a pilha de contextos, que possuem os bindings.
// Não tem systems.
class ViewThread : public ManagedEngineThread {
public:
    explicit ViewThread(std::unique_ptr<View> view);
    // INDEFINIDO: destrutor chamar stop() como "cinto de segurança", como o ~SceneRenderer de hoje (ver DESVIOS.md)

    // [D70] Publicados no setup, antes do ready: leia depois do waitReady.
    void* getNativeWindow() const { return m_nativeWindow; }
    int getWidth() const { return m_width; }
    int getHeight() const { return m_height; }

    // [§3.3] A main espera aqui o pedido de saída (SDL_QUIT ou fechar a janela).
    void waitForQuitRequest();

    // [§3.3, §3.12] A thread dona do ViewportConfig (o renderer), a quem o
    // update pede a cópia. Antes do início.
    void setViewportOwner(EngineThread* owner) { m_viewportOwner = owner; }

    // [§3.12] Os binds são objetos desta thread: só nela (tarefas de setup).
    void addAction(std::unique_ptr<InputAction> action);
    void pushContext(std::unique_ptr<InputContext> context);

protected:
    bool setup() override;
    void update(float dt) override;
    void finalizeDeletion(const std::vector<int>& ids) override;   // os binds marcados saem
    void cleanup() override;

private:
    void updateViewport();
    void processInput(const InputEvent& frame);
    void runBinding(InputBinding& binding, glm::vec2 rawValue);
    uint8_t heldModifiers() const;

    std::unique_ptr<View> m_view;

    void* m_nativeWindow = nullptr;
    int m_width = 0;
    int m_height = 0;

    std::promise<void> m_quitPromise;
    std::future<void> m_quitFuture;
    std::atomic<bool> m_quitRequested { false };

    // [§3.3] A cópia do ViewportConfig: o find sai depois do start, sem esperar.
    EngineThread* m_viewportOwner = nullptr;
    std::future<CopyList> m_viewportFind;
    bool m_viewportFindDone = false;
    std::unique_ptr<ViewportConfig> m_viewportCopy;
    std::optional<glm::ivec2> m_pendingSize;   // o resize que chegou antes da cópia

    std::vector<std::unique_ptr<InputAction>> m_actions;
    std::vector<std::unique_ptr<InputContext>> m_contexts;   // a pilha: da maior prioridade para a menor

    // [§3.12, laço, passo 2] O estado bruto, atual e anterior.
    std::unordered_set<INPUT_KEYS> m_pressedKeys;
    std::unordered_set<INPUT_KEYS> m_previousPressedKeys;
    glm::vec2 m_pointer { 0.0f };
    glm::vec2 m_previousPointer { 0.0f };
};

} // namespace lite
