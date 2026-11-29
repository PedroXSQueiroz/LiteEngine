#include <core/ui/UIThread.h>

namespace lite {

UIThread::UIThread(std::string name)
    : UnmanagedEngineThread(std::move(name)) {}

void UIThread::pumpOnce() {
    if (!m_bound) {
        // [§3.3] Na primeira bombada, já na thread de UI.
        ThreadRegistry::bindCurrent(this);
        m_bound = true;
        m_lastPump = std::chrono::steady_clock::now();
        firstPump();
    }

    if (m_stopRequested.load()) {
        // [D54] A última bombada: 2. flush final; 3. promises quebradas;
        // 4. cleanup na própria thread. Não reagenda.
        flush();
        breakPendingPromises();
        cleanup();
        ThreadRegistry::bindCurrent(nullptr);
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    const float dt = std::chrono::duration<float>(now - m_lastPump).count();
    m_lastPump = now;

    pump(dt);   // [R6] flush e depois update
    schedulePump();
}

void UIThread::requestStop() {
    // [D54] 1. Para de aceitar comandos. Os passos seguintes rodam na última
    // bombada, na thread de UI.
    stopAcceptingCommands();
    m_stopRequested.store(true);
}

void UIThread::onUIReady() {
    // [D65] Uma vez só. O backend chama do callback do ui_ready, fora da bombada.
    if (m_setupDone) return;
    m_setupDone = true;
    runSetupTasks();
}

} // namespace lite
