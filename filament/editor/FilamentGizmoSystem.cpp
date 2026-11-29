#include <filament/editor/FilamentGizmoSystem.h>

#include <filament/assets/instanceFactory/FilamentInstanceFactory.h>
#include <filament/data/assets/FilamentAsset3dTransform.h>
#include <filament/utils/FilamentTransformUtils.h>

#include <filament/TransformManager.h>
#include <filament/Viewport.h>
#include <utils/EntityManager.h>

#include <SDL.h>
#include <SDL_syswm.h>

#include <iostream>

namespace lite {

FilamentGizmoSystem::FilamentGizmoSystem(GizmoParts parts)
    : GizmoSystem(std::move(parts))
{
    // Nada de GPU aqui: a criação é por comando, no createGizmo (DV-30).
}

int FilamentGizmoSystem::createPart(const Asset3dData& data,
                                    const std::vector<std::unique_ptr<MaterialData>>& materials) {
    // [DV-34] Chamado uma vez, com a árvore inteira: a raiz "gizmo_root", sem
    // geometria, e as 9 peças como filhas. A factory dá à raiz a entidade e o
    // componente de transform, e o local identidade que ela escreve já
    // preenche o world (o motivo do setTransform explícito do createRoot
    // antigo).
    return m_overlayScene->create(
        data,
        materials,
        TransformUtils<FilamentAsset3dTransform>::build()
    );
}

glm::vec2 FilamentGizmoSystem::viewportSize() const {
    // [§3.10] Sem a cópia (antes da tarefa de setup, Fase 5, item 5): tamanho
    // nulo. Nesse ponto o gizmo ainda não está pronto, e o intersectGizmo não
    // passa da primeira checagem.
    if (!m_viewportConfig) return glm::vec2(0.0f);
    return glm::vec2(m_viewportConfig->getWidth(), m_viewportConfig->getHeight());
}

} // namespace lite
