#include <core/scene/SceneThread.h>

namespace lite {

SceneThread::SceneThread()
    : ManagedEngineThread("scene") {}

bool SceneThread::setup() {
    // Nada de backend. As tarefas de setup (finds das cópias, criação do gizmo)
    // rodam logo depois, no runSetupTasks (D49).
    return true;
}

void SceneThread::update(float dt) {
    // [D63, §3.8] Só as bordas do frame: a SceneThread não renderiza.
    const auto& threadSystems = systems();

    for (auto& system : threadSystems) system->onFrameBegin(dt);

    for (auto& system : threadSystems) system->onFrameEnd(dt);

    // [D43] Os commits do update vão num lote só, um por thread dona.
    sendQueuedCommits();
}

void SceneThread::finalizeDeletion(const std::vector<int>& /*ids*/) {
    // A SceneThread não é dona de nenhum original: os objetos da cena são do
    // renderer (D41), e aqui só circulam cópias.
}

void SceneThread::cleanup() {
    // [DV-07] Os systems morrem na própria thread.
    destroySystems();
}

} // namespace lite
