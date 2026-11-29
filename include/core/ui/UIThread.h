#pragma once

#include <atomic>
#include <chrono>
#include <string>
#include <vector>

#include <core/threading/EngineThread.h>

namespace lite {

// [DECISAO D55, D65; §3.3, §3.14; DV-44] A thread da UI, agnóstica (Pedro,
// 2026-11-29: "Você cria uma base agnóstica UIThread, essa sim receberá
// UnmanagedEngineThread"). É não gerenciada: o laço é do backend de UI, que
// agenda as bombadas na thread de UI dele e implementa as virtuais abaixo.
//   - Bombada: na primeira, bindCurrent e firstPump(); em todas, flush →
//     update; depois o backend reagenda (R6). Quando a descida pede, a última
//     faz o flush final, quebra as promises, chama o cleanup e solta o
//     bindCurrent, sem reagendar.
//   - ui_ready: o backend chama o onUIReady(), e as tarefas de setup rodam uma
//     vez, fora do flush (D65).
// Os UIElements são objetos desta thread. Ela não tem systems (D63).
class UIThread : public UnmanagedEngineThread {
public:
    explicit UIThread(std::string name);

protected:
    // [§3.3] Uma bombada, na thread de UI. O backend a chama da tarefa que agendou.
    void pumpOnce();

    // [§3.3, D54] A descida, chamada pela thread que desce: para de aceitar
    // comandos e faz a próxima bombada ser a última.
    void requestStop();

    // [D65] O ui_ready: as tarefas de setup rodam uma vez, fora do flush.
    void onUIReady();

    // O backend agenda a próxima bombada na thread de UI dele.
    virtual void schedulePump() = 0;
    // Na primeira bombada, já na thread de UI.
    virtual void firstPump() {}
    // Na última bombada, na thread de UI: o backend solta o que é dele.
    virtual void cleanup() = 0;

    // Nada por bombada além do flush: a entrada chega por invoke (§3.12), e os
    // callbacks do backend rodam fora da bombada.
    void update(float /*dt*/) override {}
    // Os elementos não são destruídos por comando nesta refatoração.
    void finalizeDeletion(const std::vector<int>& /*ids*/) override {}

private:
    bool m_bound = false;
    bool m_setupDone = false;
    std::atomic<bool> m_stopRequested { false };
    std::chrono::steady_clock::time_point m_lastPump;
};

} // namespace lite
