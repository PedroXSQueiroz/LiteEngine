#pragma once

#include <memory>

#include <core/concepts/EngineConcepts.h>
#include <core/threading/EngineThread.h>
#include <core/view/ViewThread.h>

namespace lite {

// Facade abstrato do renderer de cena. [DECISAO D61] É uma ManagedEngineThread:
// a render thread e o ciclo de vida dela vêm da base (launch → setup → laço de
// pré-início com flush → laço flush + update → stop → cleanup; D1, D8, D67).
//
// Implementações concretas (ex.: FilamentSceneRenderer) fornecem setup(),
// update(), cleanup() e finalizeDeletion(), e populam m_scene durante o setup.
// O update(dt) é o frame: os hooks dos systems da thread, na ordem de sempre,
// intercalados com as fases de render da Scene (D63, §3.8).
//
// THREADING:
// - Toda fase virtual (setup/update/cleanup/finalizeDeletion) executa NA render thread.
// - Quem chama launch() é a main (§3.3); o construtor não lança.
// - [D70; DV-48] A janela é da ViewThread: o setup lê dela o handle nativo e o
//   tamanho, publicados antes do ready dela. A main só lança o renderer depois
//   do view.waitReady().
// - A classe FILHA deve chamar stop() no próprio destrutor: o join precisa
//   completar antes da parte derivada do objeto ser destruída. O stop() do
//   destrutor desta base é apenas cinto de segurança.
//
// [DV-54] Saíram o getCurrentCamera (só a main antiga o chamava) e, com ele, o
// parâmetro CameraType do template.
template<SceneConcept SceneType>
class SceneRenderer : public ManagedEngineThread {
public:
    virtual ~SceneRenderer() { stop(); }

    // Cena concreta (nula se setup() falhou)
    SceneType* getScene() { return m_scene.get(); }

protected:
    // [DV-48] A ViewThread chega emprestada: a dona é a main (Pedro: "Renderer
    // lê da ViewThread").
    explicit SceneRenderer(ViewThread* viewThread)
        :   ManagedEngineThread("render")
        ,   m_viewThread(viewThread) {}

    // Populada pela filha em setup(); destruída pela filha em cleanup()/reset
    std::unique_ptr<SceneType> m_scene;

    // [DV-48] Emprestada. Lida no setup: o handle nativo e o tamanho (D70).
    ViewThread* m_viewThread = nullptr;
};

} // namespace lite
