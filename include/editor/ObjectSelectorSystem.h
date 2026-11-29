#pragma once

#include <core/SceneScopeSystem.h>
#include <core/data/assets/Asset3dInstance.h>
#include <core/data/assets/MeshAsset3dInstance.h>
#include <core/data/assets/CameraAsset3dInstance.h>
#include <core/scene/HighlightSet.h>
#include <core/threading/EngineThread.h>
#include <core/threading/EngineThreadCommand.h>
#include <core/utils/MathUtils.h>

#include <glm/glm.hpp>

#include <vector>
#include <cmath>
#include <utility>
#include <optional>
#include <limits>
#include <set>
#include <iostream>
#include <format>
#include <functional>
#include <future>
#include <memory>

namespace lite {

// Sistema de seleção de objetos por raio (picking) — renderer agnostic.
// Mesmo molde do WireframeSystem: deriva de SceneScopeSystem e é ligado à cena
// via attachTo(). Não implementa nenhum hook hoje (é um serviço passivo de
// consulta); derivar de SceneScopeSystem o mantém plugável no ciclo do frame
// (ex.: processar uma fila de cliques por frame no futuro).
//
// SceneType:     a cena concreta (ex.: FilamentScene) — mesmo idioma do
//                SceneRenderer<SceneType>; necessário porque Scene é template
//                sem base comum.
// TransformType: o transform concreto dos nós. A geometria vem dos contratos
//                virtuais da classe PAI MeshAsset3dInstance<TransformType>
//                (getVertex/getIndex/getBoundingBox) — nenhum tipo concreto de
//                mesh é referenciado; qualquer subclasse é selecionável.
//
// Uso (ou via subclasse que fixa os parâmetros, ex.: FilamentObjectSelectorSystem):
//   selector = make_unique<FilamentObjectSelectorSystem>();
//   selector->attachTo(liteScene);
//   selector->setCamera(cameraInstance);          // CameraAsset3dInstance da câmera
//   glm::vec3 origin = selector->getCameraPosition();
//   glm::vec3 ray    = selector->getCameraRay({mouseX, mouseY}, {width, height}, 100.0f);
//   int id = selector->intersect(origin, ray, coneHalfAngle);  // -1 = nada atingido
//
// THREADING [§3.9, DV-33]: system da SceneThread. O intersect() manda o
// predicado da fase larga num FindCommand para a thread dona da Scene (ele
// roda lá, sobre os originais) e espera as cópias; a fase fina roda aqui,
// sobre elas. Chamar só de uma EngineThread que não seja a dona da Scene: da
// dona, a espera trava; fora de uma EngineThread, o find não tem como ser
// enfileirado (DV-09). A seleção guarda cópias.
//
// LIMITAÇÕES: retorna o PRIMEIRO mesh atingido na ordem de percurso (não o
// mais próximo da câmera); nós filhos criados sem deepIds têm id -1.
template <typename SceneType, TransformConcept TransformType>
class ObjectSelectorSystem : public SceneScopeSystem {
public:
    using NodeType = Asset3dInstance<TransformType>;
    using MeshNodeType = MeshAsset3dInstance<TransformType>;

    virtual ~ObjectSelectorSystem() = default;

    // Liga o sistema à cena que ele consulta
    void attachTo(SceneType* scene) { m_scene = scene; }

    // Nó de cena da câmera — posição/view vêm da world matrix do nó (nunca da
    // view do renderer); só a projeção usa o contrato CameraAsset3dInstance.
    // [DV-43] A cópia da câmera, emprestada da navegação, que a possui.
    void setCamera(CameraAsset3dInstance<TransformType>* camera) { m_camera = camera; }

    // [§3.9, D46; DV-43] A CÓPIA do HighlightSet: a seleção escreve nela os ids
    // selecionados e a comita no lote do update. A seleção a possui porque só
    // ela escreve (Pedro: "a posse vá para os systems"). Entregue pela tarefa de
    // setup da SceneThread (Fase 5, item 5).
    void setHighlightSet(std::unique_ptr<HighlightSet> highlightSet) { m_highlightSet = std::move(highlightSet); }

    // [DV-33] "Posso fazer o picking?" (Pedro: "Predicado injetado"). O
    // configurer o monta na Fase 7 olhando o gizmo: o picking só roda se o
    // gizmo não iniciou uma ação (§3.9, passo 3). Consultado no onFrameBegin,
    // com o clique registrado; sem ele, o picking é permitido (DV-39).
    void setPickingAllowed(std::function<bool()> isPickingAllowed) { m_isPickingAllowed = std::move(isPickingAllowed); }

    // [§3.9, passo 2; DV-39] O handler do bind do clique (na SceneThread, no
    // flush) só registra o pedido: o picking roda no onFrameBegin.
    void requestPick(glm::vec2 pixel, bool additive) { m_pendingPick = PendingPick{ pixel, additive }; }

    // [D57, R8; §3.9] A seleção solta as cópias marcadas para deleção. Roda
    // sempre, mesmo com o frame pulado.
    void onFrameBegin(float deltaTime) override {
        // [§3.9, passo 3; DV-39] O clique registrado. O raio sai da cópia da
        // câmera e do tamanho do viewport, com o alcance de hoje (10000). Sem
        // predicado, o picking é permitido (Pedro: "Roda").
        if (m_pendingPick) {
            const PendingPick request = *m_pendingPick;
            m_pendingPick.reset();
            if (m_camera && (!m_isPickingAllowed || m_isPickingAllowed())) {
                const glm::vec3 origin = getCameraPosition();
                const glm::vec3 ray = MathUtils::calcScreenPixelRay(m_camera, request.pixel, viewportSize(), 10000.0f);
                const float coneHalfAngle = m_camera->getFieldOfViewInRadians() * 0.5f;
                pick(origin, ray, coneHalfAngle, request.additive);
            }
        }

        bool changed = false;
        for (auto it = m_selectedObjects.begin(); it != m_selectedObjects.end();) {
            if ((*it)->isDeleted()) {
                it = m_selectedObjects.erase(it);
                changed = true;
            } else {
                ++it;
            }
        }
        if (!changed) return;

        // Solta as raízes copiadas que não possuem mais nenhum nó selecionado.
        std::erase_if(m_selectionCopies, [this](const std::unique_ptr<EngineThreadBounded>& copy) {
            const auto* root = dynamic_cast<const NodeType*>(copy.get());
            if (!root) return true;
            for (const NodeType* selected : m_selectedObjects) {
                if (containsNode(*root, selected)) return false;
            }
            return true;
        });

        broadcastSelectionChange();
        updateHighlight();
    }

    glm::vec3 getCameraPosition() const {
        if (!m_camera) return glm::vec3(0.0f);
        return glm::vec3(m_camera->getWorldMatrix()[3]);
    }

    // origin: início do segmento (mundo); ray: direção JÁ escalada pelo
    // alcance (mundo) — o teste cobre apenas o segmento [origin, origin+ray].
    // coneHalfAngle: meio-ângulo (radianos) do cone que envolve a direção do
    // raio; a broad phase mantém só objetos cuja esfera envolvente cai DENTRO
    // desse cone (direcional) e ao alcance do segmento. Calcule-o a partir da
    // abertura (FOV) da câmera no chamador.
    // Retorna o id do mesh de menor t cuja geometria é atingida, ou -1.
    // [§3.9, DV-33] Fase larga no find (o predicado viaja no FindCommand e
    // roda na dona da Scene) e fase fina aqui, sobre as cópias; elas são
    // descartadas no fim. Quem precisa delas (a seleção) usa o intersectCopies.
    int intersect(const glm::vec3& origin, const glm::vec3& ray, float coneHalfAngle) {
        CopyList candidates;
        return intersectCopies(origin, ray, coneHalfAngle, candidates);
    }

    // Mesma varredura do intersect() acima, porém sobre um conjunto de roots
    // JÁ escolhido pelo chamador — sem broad phase (o cone/alcance vive no
    // filtro do find(), ou seja, antes deste ponto).
    // Serve para consultar conjuntos que não estão na cena deste selector (ex.:
    // o gizmo, que vive em outra Scene): chama-se primeiro com os roots do
    // gizmo e, se voltar -1, chama-se o intersect() normal com o MESMO raio.
    // Retorna o id do mesh de menor t (mais próximo da origem), ou -1.
    int intersect(const glm::vec3& origin, const glm::vec3& ray,
                  const std::vector<NodeType*>& roots) {
        // t é comparável entre meshes: o segmento de mundo é o mesmo, apenas
        // transformado para o espaço local de cada mesh.
        int bestId = -1;
        float bestT = std::numeric_limits<float>::max();
        for (auto* root : roots) {
            if (root == nullptr) continue;
            intersectNode(*root, origin, ray, bestId, bestT);
        }
        return bestId;
    }

    void addSelected(Asset3dInstance<TransformType>* newSelected)
    {
        // [DV-33] Pelo id: cada find traz cópias novas, então o mesmo nó chega
        // em ponteiros diferentes.
        if( !isSelected(newSelected->getId()) ) {
            m_selectedObjects.insert(newSelected);
            broadcastSelectionChange();
        }
    }

    void clearSelected()
    {
        m_selectedObjects.clear();
        // [§3.9, Posse] As raízes copiadas que possuíam os nós selecionados.
        m_selectionCopies.clear();
        broadcastSelectionChange();
    }

    glm::vec3 getSelectionMedianPoint()
    {
        std::vector<glm::vec3> positions;
        positions.reserve(m_selectedObjects.size());

        for(Asset3dInstance<TransformType>* selected : m_selectedObjects)
        {
            glm::vec3 position = selected->getTransform()->getPosition(true);
            std::cout << std::format("Calculating median point => x:{}, y:{}, z:{}", position.x, position.y, position.z) << std::endl;
            positions.push_back(position);
        }

        return MathUtils::centroid(positions);
    }

    std::vector<std::function<void(std::set<Asset3dInstance<TransformType>*>)>> m_onSelectedObjectsChange;
    
protected:
    
    void broadcastSelectionChange(){
        for(std::function<void(std::set<Asset3dInstance<TransformType>*>)> callback : m_onSelectedObjectsChange)
                callback(m_selectedObjects);
    }

    // Expande [mn, mx] com a AABB (em mundo) de todos os meshes descendentes de
    // `node`. hasGeometry vira true na primeira contribuição — enquanto false,
    // mn/mx não têm valor válido. Broad-phase do filtro por distância no
    // intersect(); getBoundingBox() é lazy (cacheia na 1ª chamada).
    static void accumulateWorldBounds(Node& node, glm::vec3& mn, glm::vec3& mx, bool& hasGeometry) {
        // Os elos da árvore são Node: o cast é o que identifica um mesh (o
        // isMesh() anterior era redundante com ele).
        if (auto* mesh = dynamic_cast<MeshNodeType*>(&node)) {
            const std::vector<glm::vec3> bounds = mesh->getBoundingBox();
            if (bounds.size() >= 2) {
                const glm::mat4 world = mesh->getWorldMatrix();
                // 8 cantos da AABB local → mundo (cobre rotação e escala)
                for (int i = 0; i < 8; ++i) {
                    const glm::vec3 corner(
                        (i & 1) ? bounds[1].x : bounds[0].x,
                        (i & 2) ? bounds[1].y : bounds[0].y,
                        (i & 4) ? bounds[1].z : bounds[0].z);
                    const glm::vec3 wc = glm::vec3(world * glm::vec4(corner, 1.0f));
                    if (!hasGeometry) { mn = mx = wc; hasGeometry = true; }
                    else { mn = glm::min(mn, wc); mx = glm::max(mx, wc); }
                }
            }
        }
        for (auto& child : node.children) {
            accumulateWorldBounds(*child, mn, mx, hasGeometry);
        }
    }

    // Percorre a subárvore; atualiza bestId/bestT com o hit de menor t.
    void intersectNode(Node& node, const glm::vec3& origin, const glm::vec3& ray,
                       int& bestId, float& bestT) {
        // Os elos da árvore são Node: o cast é o que identifica um mesh (o
        // isMesh() anterior era redundante com ele).
        if (auto* mesh = dynamic_cast<MeshNodeType*>(&node)) {
            if (std::optional<float> t = meshHit(*mesh, origin, ray); t && *t < bestT) {
                bestT = *t;
                bestId = mesh->getId();
            }
        }
        for (auto& child : node.children) {
            intersectNode(*child, origin, ray, bestId, bestT);
        }
    }

    // Retorna o MENOR t (∈[0,1], parâmetro ao longo do segmento de mundo) entre
    // todos os triângulos atingidos, ou nullopt se o mesh não é atingido.
    std::optional<float> meshHit(MeshNodeType& mesh, const glm::vec3& worldOrigin, const glm::vec3& worldRay) {
        // Geometria e bounding box são locais ao mesh: leva o segmento para o
        // espaço local (direção NÃO normalizada — t em [0,1] cobre o segmento
        // inteiro em qualquer espaço, mesmo com escala não uniforme).
        const glm::mat4 invWorld = glm::inverse(mesh.getWorldMatrix());
        const glm::vec3 o = glm::vec3(invWorld * glm::vec4(worldOrigin, 1.0f));
        const glm::vec3 d = glm::vec3(invWorld * glm::vec4(worldRay, 0.0f));

        const std::vector<glm::vec3> bounds = mesh.getBoundingBox();
        if (bounds.size() < 2 || !segmentIntersectsAabb(o, d, bounds[0], bounds[1])) {
            return std::nullopt;
        }

        const std::vector<glm::vec3> vertices = mesh.getVertex();
        const std::vector<int64_t> indices = mesh.getIndex();
        std::optional<float> best;
        for (size_t i = 0; i + 2 < indices.size(); i += 3) {
            const glm::vec3& a = vertices[static_cast<size_t>(indices[i])];
            const glm::vec3& b = vertices[static_cast<size_t>(indices[i + 1])];
            const glm::vec3& c = vertices[static_cast<size_t>(indices[i + 2])];
            float t;
            if (mollerTrumbore(o, d, a, b, c, t) && t >= 0.0f && t <= 1.0f && (!best || t < *best)) {
                best = t;
            }
        }
        return best;
    }

    // Slab test do segmento o + t*d, t em [0,1], contra a AABB [mn, mx]
    static bool segmentIntersectsAabb(const glm::vec3& o, const glm::vec3& d,
                                      const glm::vec3& mn, const glm::vec3& mx) {
        float tMin = 0.0f;
        float tMax = 1.0f;
        for (int axis = 0; axis < 3; ++axis) {
            if (std::abs(d[axis]) < 1e-8f) {
                if (o[axis] < mn[axis] || o[axis] > mx[axis]) return false;
            } else {
                float inv = 1.0f / d[axis];
                float t0 = (mn[axis] - o[axis]) * inv;
                float t1 = (mx[axis] - o[axis]) * inv;
                if (t0 > t1) std::swap(t0, t1);
                tMin = std::max(tMin, t0);
                tMax = std::min(tMax, t1);
                if (tMin > tMax) return false;
            }
        }
        return true;
    }

    // Möller–Trumbore sem backface culling; t sai na unidade do vetor d
    static bool mollerTrumbore(const glm::vec3& o, const glm::vec3& d,
                               const glm::vec3& a, const glm::vec3& b,
                               const glm::vec3& c, float& t) {
        constexpr float eps = 1e-8f;
        const glm::vec3 e1 = b - a;
        const glm::vec3 e2 = c - a;
        const glm::vec3 p = glm::cross(d, e2);
        const float det = glm::dot(e1, p);
        if (std::abs(det) < eps) return false;
        const float invDet = 1.0f / det;
        const glm::vec3 s = o - a;
        const float u = glm::dot(s, p) * invDet;
        if (u < 0.0f || u > 1.0f) return false;
        const glm::vec3 q = glm::cross(s, e1);
        const float v = glm::dot(d, q) * invDet;
        if (v < 0.0f || u + v > 1.0f) return false;
        t = glm::dot(e2, q) * invDet;
        return true;
    }

    // [§3.9; DV-39] O tamanho do viewport, para o raio do clique. O backend o
    // sobrescreve com a cópia do ViewportConfig, como no gizmo (Pedro: "Manter o
    // virtual"). O padrão é 0,0 porque o gizmo instancia esta base; com tamanho
    // nulo, o raio sai zerado e nada é atingido.
    virtual glm::vec2 viewportSize() const { return glm::vec2(0.0f); }

    SceneType* m_scene = nullptr;
    CameraAsset3dInstance<TransformType>* m_camera = nullptr;
    std::set<Asset3dInstance<TransformType>*> m_selectedObjects = {};

private:
    // [§3.9, passos 2 a 4; DV-33] A fase larga é o predicado de sempre: viaja
    // no FindCommand e roda na thread dona da Scene, sobre os originais. Aqui
    // se espera o future e se faz a fase fina sobre as cópias recebidas, que
    // ficam em `copies` (são elas que possuem o mesh atingido).
    int intersectCopies(const glm::vec3& origin, const glm::vec3& ray, float coneHalfAngle, CopyList& copies) {
        if (!m_scene) return -1;

        const float rayLength = glm::length(ray);
        if (rayLength < 1e-8f) return -1;
        const glm::vec3 rayDir = ray / rayLength;

        // [R14] Capturas por valor: o predicado roda depois, na outra thread.
        //FIXME: é possível usar Asset3dInstance ao invés de auto?
        std::future<CopyList> found = m_scene->find([origin, rayDir, rayLength, coneHalfAngle](auto* node) {
            if (node == nullptr) return false;
            // [R5] isDeleted() primeiro: as instâncias deletadas ficam no mapa
            // da Scene até a segunda passada da deleção.
            if (node->isDeleted()) return false;
            // [DV-33] Só raízes: o find da Fase 3 percorre todos os nós da
            // Scene, e o de antes só via as raízes (os filhos vêm na cópia
            // profunda delas).
            if (node->parent) return false;

            // Esfera envolvente (mundo) de todos os meshes descendentes. Usa o
            // RAIO do bounding box, não o pivô — asset cujo pivô está longe mas
            // a malha perto não é descartado.
            glm::vec3 mn, mx;
            bool hasGeometry = false;
            accumulateWorldBounds(*node, mn, mx, hasGeometry);
            if (!hasGeometry) return true; // nó sem mesh: nada a cular → mantém

            const glm::vec3 center = 0.5f * (mn + mx);
            const float radius = 0.5f * glm::length(mx - mn);
            const glm::vec3 toCenter = center - origin;
            const float dist = glm::length(toCenter);

            // Alcance: esfera além do fim do segmento → descarta.
            if (dist > rayLength + radius) return false;
            // Origem dentro da esfera → mantém (ângulo indefinido).
            if (dist <= radius) return true;

            // Direcional: o ângulo do centro à direção do raio, descontado o
            // meio-ângulo subentendido pela esfera (asin(r/dist)), tem de caber
            // no cone.
            const float alpha = std::acos(glm::clamp(glm::dot(toCenter / dist, rayDir), -1.0f, 1.0f));
            const float beta = std::asin(radius / dist);
            return (alpha - beta) <= coneHalfAngle;
        });

        // [§3.9, passo 3] A espera fica no update, fora do flush.
        try {
            copies = found.get();
        } catch (const std::future_error&) {
            return -1;   // [D54] a dona parou: a promise foi quebrada
        }

        // A varredura em si é a sobrecarga pública acima, sobre o tipo BASE dos
        // nós (Asset3dInstance<TransformType>, o ancestral comum dos meshes).
        std::vector<NodeType*> candidates;
        candidates.reserve(copies.size());
        for (const std::unique_ptr<EngineThreadBounded>& copy : copies) {
            if (auto* node = dynamic_cast<NodeType*>(copy.get())) candidates.push_back(node);
        }
        return intersect(origin, ray, candidates);
    }

    // [§3.9, passos 2 a 8; DV-33] O picking de um clique: fase larga e fina,
    // seleção pela cópia atingida, aviso aos interessados (o callback leva a
    // seleção ao gizmo, que se posiciona) e o HighlightSet comitado no lote.
    // Roda na SceneThread, no update: o onFrameBegin o chama com o clique que o
    // requestPick registrou (DV-39).
    void pick(const glm::vec3& origin, const glm::vec3& ray, float coneHalfAngle, bool additive) {
        CopyList copies;
        const int hitId = intersectCopies(origin, ray, coneHalfAngle, copies);
        if (hitId < 0) return;   // nada atingido: a seleção não muda, como antes

        // A cópia atingida e a raiz copiada que a possui.
        NodeType* hit = nullptr;
        std::unique_ptr<EngineThreadBounded> owningRoot;
        for (std::unique_ptr<EngineThreadBounded>& copy : copies) {
            auto* root = dynamic_cast<NodeType*>(copy.get());
            if (!root) continue;
            if (NodeType* found = findById(*root, hitId)) {
                hit = found;
                owningRoot = std::move(copy);
                break;
            }
        }
        if (!hit) return;

        if (!additive) clearSelected();
        if (isSelected(hitId)) return;   // clique aditivo num nó já selecionado: nada muda

        // [R3] A seleção mantém viva a raiz copiada que possui o nó (§3.9, Posse).
        m_selectionCopies.push_back(std::move(owningRoot));
        addSelected(hit);
        updateHighlight();
    }

    // [§3.9, passos 7 e 8] Os ids selecionados na cópia do HighlightSet,
    // comitada no lote do update.
    void updateHighlight() {
        if (!m_highlightSet) return;
        std::set<int> ids;
        for (const NodeType* selected : m_selectedObjects) ids.insert(selected->getId());
        m_highlightSet->setIds(std::move(ids));
        ThreadRegistry::current()->queueCommit(*m_highlightSet);
    }

    bool isSelected(int id) const {
        for (const NodeType* selected : m_selectedObjects) {
            if (selected->getId() == id) return true;
        }
        return false;
    }

    // Percurso em profundidade atrás de um id, numa árvore de cópias.
    static NodeType* findById(Node& node, int id) {
        if (auto* instance = dynamic_cast<NodeType*>(&node); instance && instance->getId() == id) return instance;
        for (auto& child : node.children) {
            if (NodeType* found = findById(*child, id)) return found;
        }
        return nullptr;
    }

    static bool containsNode(const Node& node, const Node* target) {
        if (&node == target) return true;
        for (const auto& child : node.children) {
            if (containsNode(*child, target)) return true;
        }
        return false;
    }

    // [§3.9, Posse; DV-33] As raízes copiadas que possuem os nós selecionados:
    // o mesh atingido pode ser filho dentro de uma cópia profunda.
    std::vector<std::unique_ptr<EngineThreadBounded>> m_selectionCopies;

    // [DV-43] A cópia do HighlightSet, possuída pela seleção.
    std::unique_ptr<HighlightSet> m_highlightSet;

    // [DV-33] "Posso fazer o picking?", consultado no onFrameBegin (DV-39).
    std::function<bool()> m_isPickingAllowed;

    // [§3.9, passo 2; DV-39] O clique registrado pelo handler, à espera do
    // onFrameBegin. Um clique novo no mesmo frame substitui o anterior.
    struct PendingPick {
        glm::vec2 pixel;
        bool additive;
    };
    std::optional<PendingPick> m_pendingPick;
};

} // namespace lite
