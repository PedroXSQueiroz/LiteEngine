#pragma once

#include <vector>

#include <core/threading/EngineThread.h>

namespace lite {

// [DECISAO D46, D63; DV-30] A thread da lógica da cena (Fase 5, item 1,
// antecipado a pedido do Pedro em 2026-11-17). Contém "a lógica de
// acontecimentos da cena não atribuída a nenhum asset3dInstance". Não
// renderiza nem toca o backend: os systems dela (navegação, seleção e a lógica
// do gizmo) trabalham sobre cópias e mandam comandos às threads donas.
//
//   update(dt) = onFrameBegin de todos os systems → onFrameEnd de todos →
//                envio do lote dos commits do update (D43). E mais nada (§3.8).
class SceneThread : public ManagedEngineThread {
public:
    SceneThread();
    // INDEFINIDO: destrutor chamar stop() como "cinto de segurança", como o ~SceneRenderer de hoje (ver DESVIOS.md)

protected:
    bool setup() override;                                         // nada de backend
    void update(float dt) override;
    void finalizeDeletion(const std::vector<int>& ids) override;   // sem originais: nada a destruir
    void cleanup() override;                                       // os systems morrem aqui (DV-07)
};

} // namespace lite
