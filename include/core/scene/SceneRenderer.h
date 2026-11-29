#pragma once

#include <thread>
#include <mutex>
#include <atomic>
#include <future>
#include <queue>
#include <functional>
#include <memory>
#include <string>
#include <chrono>

#include <glm/glm.hpp>

#include <core/view/View.h>
#include <core/concepts/EngineConcepts.h>
#include <core/threading/EngineThread.h>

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
// - A classe FILHA deve chamar stop() no próprio destrutor: o join precisa
//   completar antes da parte derivada do objeto ser destruída. O stop() do
//   destrutor desta base é apenas cinto de segurança.
template<SceneConcept SceneType, CameraConcept CameraType>
class SceneRenderer : public ManagedEngineThread {
public:
    virtual ~SceneRenderer() { stop(); }

    // Cena concreta (nula se setup() falhou)
    SceneType* getScene() { return m_scene.get(); }

    virtual CameraType* getCurrentCamera() = 0;

protected:
    SceneRenderer(
            lite::View* view
            // void* nativeWindowHandle
        ,   int width
        ,   int height)
        :   ManagedEngineThread("render")
        ,   m_view(view)
            // m_nativeWindowHandle(nativeWindowHandle)
        ,   m_width(width)
        ,   m_height(height) {}

    // void* m_nativeWindowHandle;
    int m_width;
    int m_height;

    // Populada pela filha em setup(); destruída pela filha em cleanup()/reset
    std::unique_ptr<SceneType> m_scene;

    //TODO: MAYBE SHOULD BE UNITQUE PTR
    lite::View* m_view;
};

} // namespace lite
