#pragma once

#include <core/SceneScopeSystem.h>
#include <core/threading/EngineThread.h>
#include <core/threading/EngineThreadCommand.h>
#include <core/input/InputActionEvent.h>
#include <core/data/assets/Asset3dData.h>
#include <core/data/assets/MeshAsset3dData.h>
#include <core/data/assets/CameraAsset3dInstance.h>
#include <core/data/assets/MaterialData.h>
#include <core/assets/importer/Asset3dImporter.h>
#include <core/utils/MathUtils.h>
#include <editor/ObjectSelectorSystem.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <array>
#include <cmath>
#include <future>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>
#include <ranges>

namespace lite {

// Uma peça do gizmo: os DADOS do modelo (não a instância) + seus materiais.
// Move-only: Asset3dData não é copiável nem movível (tem
// vector<unique_ptr<Asset3dData>> children e destrutor declarado), então a peça
// carrega o ponteiro e a posse.
struct GizmoPart {
    std::unique_ptr<Asset3dData> data;
    std::vector<std::unique_ptr<MaterialData>> materials;
};

// Os 9 modelos que compõem o gizmo — um por eixo de cada modo. Importados pela
// main (Assimp) e entregues ao sistema no construtor; o createGizmo (tarefa de
// setup da SceneThread) faz os create na cena de overlay, que são comandos ao
// renderer (DV-30). Move-only (ver GizmoPart).
struct GizmoParts {
    GizmoPart moveX, moveY, moveZ;
    GizmoPart rotateX, rotateY, rotateZ;
    GizmoPart scaleX, scaleY, scaleZ;
};

enum GizmoAction : size_t {
    MOVE_X = 0, MOVE_Y, MOVE_Z,
    ROTATE_X, ROTATE_Y, ROTATE_Z,
    SCALE_X, SCALE_Y, SCALE_Z,
    SLOT_COUNT
};

// Enum em C++ não tem método: o equivalente é função livre no mesmo namespace,
// que a ADL encontra sem qualificar (toString(action)). SLOT_COUNT é sentinela
// de contagem, não uma ação — cai no "UNKNOWN" junto com valores inválidos.
constexpr std::string_view toString(GizmoAction action) noexcept {
    switch (action) {
        case MOVE_X:   return "MOVE_X";
        case MOVE_Y:   return "MOVE_Y";
        case MOVE_Z:   return "MOVE_Z";
        case ROTATE_X: return "ROTATE_X";
        case ROTATE_Y: return "ROTATE_Y";
        case ROTATE_Z: return "ROTATE_Z";
        case SCALE_X:  return "SCALE_X";
        case SCALE_Y:  return "SCALE_Y";
        case SCALE_Z:  return "SCALE_Z";
        default:       return "UNKNOWN";
    }
}

// Permite `std::cout << action` — também achado por ADL.
inline std::ostream& operator<<(std::ostream& os, GizmoAction action) {
    return os << toString(action);
}

// Eixo de MUNDO da ação (unitário), independente do modo: MOVE_X, ROTATE_X e
// SCALE_X compartilham o eixo X. SLOT_COUNT e valores inválidos → vetor nulo.
// (Quando existir gizmo em espaço local, este é o ponto que passa a devolver a
// coluna correspondente da world matrix do objeto.)
inline glm::vec3 axisOf(GizmoAction action) noexcept {
    switch (action) {
        case MOVE_X: case ROTATE_X: case SCALE_X: return {1.0f, 0.0f, 0.0f};
        case MOVE_Y: case ROTATE_Y: case SCALE_Y: return {0.0f, 1.0f, 0.0f};
        case MOVE_Z: case ROTATE_Z: case SCALE_Z: return {0.0f, 0.0f, 1.0f};
        default:                                  return {0.0f, 0.0f, 0.0f};
    }
}

// Sistema do gizmo de transformação — renderer agnostic.
//
// [DECISAO D46, D63; DV-30, DV-34] System da SceneThread (Pedro, 2026-11-17: o
// gizmo é lógica da cena, não render). Ações, arrasto, escala pela distância
// da câmera e picking das peças, sobre CÓPIAS. Fala com o renderer por
// comandos: um create só, com o gizmo inteiro (DV-34), e os commits em lote do
// update (D43). O desenho é do overlay genérico do renderer, que não sabe nada
// do gizmo.
//
// SceneType/TransformType: mesmo idioma do ObjectSelectorSystem<SceneType,
// TransformType> — são necessários porque a base possui o selector do gizmo
// (picking dos eixos), que é template sobre esses dois tipos. Com eles a base
// também consegue percorrer os nós (Asset3dInstance<TransformType>), então o
// intersectGizmo inteiro é agnóstico.
//
template <SceneConcept SceneType, TransformConcept TransformType>
class GizmoSystem : public SceneScopeSystem {
public:
    
    using GizmoSceneType = SceneType;
    using GizmoTransformType = TransformType;
    using NodeType = Asset3dInstance<TransformType>;
    using SelectorType = ObjectSelectorSystem<SceneType, TransformType>;

    std::optional<GizmoAction> m_gizmoAction = std::nullopt;

    // [DV-30] As peças voltaram para a lógica: o createGizmo as cria por
    // comando. O tamanho da view saiu do construtor: vem da cópia do
    // ViewportConfig (§3.10), pelo viewportSize() da classe concreta.
    explicit GizmoSystem(GizmoParts parts)
    {
        m_parts[MOVE_X]   = std::move(parts.moveX);
        m_parts[MOVE_Y]   = std::move(parts.moveY);
        m_parts[MOVE_Z]   = std::move(parts.moveZ);
        m_parts[ROTATE_X] = std::move(parts.rotateX);
        m_parts[ROTATE_Y] = std::move(parts.rotateY);
        m_parts[ROTATE_Z] = std::move(parts.rotateZ);
        m_parts[SCALE_X]  = std::move(parts.scaleX);
        m_parts[SCALE_Y]  = std::move(parts.scaleY);
        m_parts[SCALE_Z]  = std::move(parts.scaleZ);

        m_partIds.fill(-1);

        m_initialBoundingBoxExtension = glm::vec3(0, 0, 0);
        m_initialGizmoScale = glm::vec3(0, 0, 0);
    }

    ~GizmoSystem() override = default;

    // --- Hooks do lifecycle ---

    // [DV-30] Roda na SceneThread, sobre as cópias. A criação do gizmo é do
    // createGizmo (tarefa de setup); antes dele, o m_initialized fica false e o
    // hook não faz nada.
    void onFrameBegin(float deltaTime) override {
        if (!m_initialized) return;

        float gizmoTargetScaleWorld = calcGizmoScaleFactor(m_gizTargetSizeOnScreen);
        
        if(m_initialized)
        {
            //TODO: INVOCAR AQUI O APPLY GIZMO TRANSFORMS, 
            // PARA ISSO É NECESSÁRIO JÁ TER IMPLEMENTANDO O SISTEMA DE SELEÇÃO E INVOCAR A OBTENÇÃO DO RAIO AQUI
        }
        
        
        if(glm::length( m_initialBoundingBoxExtension ) > 0)
        {
            float gizmoScaleFactor = gizmoTargetScaleWorld / m_initialBoundingBoxExtension.y;
            glm::vec3 currentGizmoScale = gizmoScaleFactor * m_initialGizmoScale;
            // Escreve a escala montando a matriz direto, SEM passar pelo
            // modifyComponent/decompose (opção A, por precaução): o root está na
            // origem com rotação identidade, então a matriz é só a escala.
            // ATENÇÃO: quando o gizmo passar a ser posicionado no objeto
            // selecionado, esta linha precisa compor a translação (T * S).
            // getGizmoTransform()->setLocalMatrix(glm::scale(glm::mat4(1.0f), currentGizmoScale));
            getGizmoTransform()->setScale(currentGizmoScale);

            // [D43] O transitório da cópia da raiz vai no lote do update. Só
            // quando a escala muda: o commit leva uma cópia profunda da raiz.
            if (!m_committedGizmoScale || *m_committedGizmoScale != currentGizmoScale) {
                ThreadRegistry::current()->queueCommit(*m_root);
                m_committedGizmoScale = currentGizmoScale;
            }
        }else{
            m_initialGizmoScale = getGizmoTransform()->getScale();
            // [DV-30] A raiz agora vem da factory e não é mesh: o mesmo cálculo
            // do getCompleteBoundingBox, pelo helper privado.
            std::vector<glm::vec3> boundingBox = completeBoundingBox(*m_root);
            m_initialBoundingBoxExtension = boundingBox[1] - boundingBox[0];
        }

        // //INVOKE APPLY GIZMO TRANSFORM HERE
        // m_currentCamPosition = this->m_camera->getTransform()->getPosition();

        // m_currentCamRay = MathUtils::calcScreenPixelRay(
        //     this->m_camera,
        //     camPosition,
        //     glm::vec2(m_viewWidth, m_viewHeight),
        //     10000.0f
        // );

        // applyGizmoTransforms(m_currentCamPosition, m_currentCamRay);
        applyGizmoTransforms(m_currentCamPosition, m_currentCamRay);
    }

    // [§3.10; DV-40] O movimento do ponteiro (Pedro: "Evento direto"), no lugar
    // do SDL_Event: atualiza o raio do arrasto, que o onFrameBegin aplica. Roda
    // na SceneThread, no flush (passo 5).
    void onPointerMove(const InputActionEvent& event)
    {
        if (!this->m_camera) return;

        m_currentCamPosition = this->m_camera->getTransform()->getPosition();

        m_currentCamRay = MathUtils::calcScreenPixelRay(
            this->m_camera,
            event.pointer,
            viewportSize(),
            10000.0f
        );
    }

    // [§3.10, §3.9 passo 2; DV-40] O botão esquerdo, pressionar e soltar: o
    // valor do bind diz qual (1 pressionado, 0 solto). Pressionar acha a peça e
    // começa a ação; soltar termina. O gizmo trata o clique antes da seleção: o
    // bind dele vem antes do bind do selector (configurer, Fase 7).
    void onPointerButton(const InputActionEvent& event)
    {
        // O raio do pixel do clique, como o digestInput fazia em todo evento.
        onPointerMove(event);
        if (!this->m_camera) return;

        //------------------------------------------------------------------------------------------------
        //CLICK PRESSED
        //------------------------------------------------------------------------------------------------
        if(event.value.x != 0.0f)
        {
            
            // Meio-ângulo do cone de broad-phase = metade da abertura de lente
            // (FOV vertical) da câmera.
            float coneHalfAngle = m_camera->getFieldOfViewInRadians() * 0.5f;
            
            //------------------------------------------------------------------------------------------------
            //ENCONTRA PARTE DO GIZMO
            //------------------------------------------------------------------------------------------------
            if(!m_gizmoAction.has_value())
            {
                
                m_gizmoAction = intersectGizmo(
                    m_currentCamPosition,
                    m_currentCamRay,
                    coneHalfAngle
                );

                if(m_gizmoAction.has_value())
                {
                    
                    
                    GizmoAction currentGizmoAction = m_gizmoAction.value();
                    
                    startingGizmoLocation = getGizmoTransform()->getPosition();
                    
                    startingDraggingDistance = getDistanceOnAxis(
                            axisOf(m_gizmoAction.value())
                        ,   m_currentCamPosition
                        ,   m_currentCamRay
                        ,   startingGizmoLocation
                    );

                    // glm::vec3 medianPoint(0,0,0); 
                    // for(Asset3dInstance<TransformType>* currentOperatingAsset : m_operatingAssets)
                    // {
                    //     medianPoint += currentOperatingAsset->getTransform()->getPosition(true);
                    // }
                    // medianPoint /= m_operatingAssets.size();
                    // Snapshot do estado inicial + pivô do conjunto. Ambos ficam
                    // CONGELADOS até o mouse-up: recalcular o pivô a cada frame
                    // realimentaria o drag (o grupo "fugiria" do cursor).
                    m_initialWorldMatricesOperatingAssets.clear();
                    std::vector<glm::vec3> operatingPositions;
                    operatingPositions.reserve(m_operatingAssets.size());

                    for(const auto& [id, instance] : m_operatingAssets)
                    {
                        m_initialWorldMatricesOperatingAssets.emplace(id, instance->getTransform()->getWorldMatrix());
                        operatingPositions.push_back(instance->getTransform()->getPosition(true));
                    }

                    m_groupPivot = MathUtils::centroid(operatingPositions);

                    // startingDragginObjectLocation = medianPoint;
                    
                    startingTurningAngle = getAngleOnAxisOnDegrees(
                            axisOf(m_gizmoAction.value())
                        ,   m_currentCamPosition
                        ,   m_currentCamRay
                        ,   startingGizmoLocation
                    );

                    //TODO: TENTAR OBTER MEDIANA OU CONTINUAR PEGANDO O VALOR DO ÚLTIMO?
                    if(m_operatingAssets.size() > 0)
                    {
                        auto asset = m_operatingAssets.begin()->second;
    
                        startingTurningObjectRotation = asset->getTransform()->getRotation();
                        startingSizeObjectScale = asset->getTransform()->getScale();
    
                        startingScaleFactorDistance = startingDraggingDistance; 
                    }

                    m_gizmoAction = currentGizmoAction;
                }
            }

        }
        else
        {
            m_gizmoAction = std::nullopt;
        }
    }

    // O delta do drag vira UMA matriz, aplicada sobre a world matrix que cada
    // asset tinha no mouse-down:
    //
    //     Mi      = T(pi) · Δ · T(-pi)
    //     world'i = Mi · world0i
    //
    // O modo (conjunto × individual) não muda a fórmula, só a origem de `pi`:
    // o centroid da seleção ou o centro do próprio objeto. Para translação os
    // dois se equivalem — T(p)·T(d)·T(-p) = T(d), o pivô se cancela.
    void applyGizmoTransforms(glm::vec3 currentCamLocation, glm::vec3 cameraRayDirection)
    {
        if(m_gizmoAction.has_value() && m_operatingAssets.size() > 0)
        {
            glm::mat4 delta = glm::mat4(1.0f);

            if( m_gizmoAction == GizmoAction::MOVE_X ||
                m_gizmoAction == GizmoAction::MOVE_Y ||
                m_gizmoAction == GizmoAction::MOVE_Z)
            {
                float draggingDistance = getDistanceOnAxis(
                    axisOf(m_gizmoAction.value())
                    ,   currentCamLocation
                    ,   cameraRayDirection
                    ,   startingGizmoLocation
                ) - startingDraggingDistance;

                delta = glm::translate(
                    glm::mat4(1.0f),
                    axisOf(m_gizmoAction.value()) * draggingDistance
                );

                std::cout << std::format("Dragging gizmo: {} distance: {}", toString(m_gizmoAction.value()), draggingDistance) << std::endl;
            }
            else if(
                m_gizmoAction == GizmoAction::ROTATE_X ||
                m_gizmoAction == GizmoAction::ROTATE_Y ||
                m_gizmoAction == GizmoAction::ROTATE_Z
            )
            {
                float turningAngle =
                getAngleOnAxisOnDegrees(
                        axisOf(m_gizmoAction.value())
                    ,   currentCamLocation
                    ,   cameraRayDirection
                    ,   startingGizmoLocation
                ) - startingTurningAngle;

                // NaN = ângulo inválido (raio paralelo ao plano / cursor no
                // centro) — pula o frame para não propagar NaN à rotação.
                if (std::isnan(turningAngle)) return;

                // NÃO somar o ângulo a componentes do quatérnion: quatérnion
                // não é (θx, θy, θz). Monta-se o DELTA de rotação com
                // angleAxis (quatérnion unitário). Somar graus a q.x/y/z produz
                // um quatérnion NÃO unitário → mat4_cast o interpreta como
                // rotação * |q|² → vira escala (estica e some).
                delta = glm::mat4_cast(glm::angleAxis(
                    glm::radians(turningAngle),
                    axisOf(m_gizmoAction.value())));

                std::cout << std::format("Rotating gizmo: {} angle: {}", toString(m_gizmoAction.value()), turningAngle) << std::endl;
            }
            else if(
                m_gizmoAction == GizmoAction::SCALE_X ||
                m_gizmoAction == GizmoAction::SCALE_Y ||
                m_gizmoAction == GizmoAction::SCALE_Z
            )
            {
                float scalingDistance =
                getDistanceOnAxis(
                    axisOf(m_gizmoAction.value())
                    ,   currentCamLocation
                    ,   cameraRayDirection
                    ,   startingGizmoLocation
                ) - startingScaleFactorDistance;

                // Fator MULTIPLICATIVO (1 = tamanho do mouse-down): a matriz
                // compõe com a escala que o objeto já tinha, em vez de somar a
                // um valor absoluto.
                float factor = 1.0f + scalingDistance / startingScaleFactorDistance;

                glm::vec3 factors = glm::vec3(1.0f, 1.0f, 1.0f);

                switch(m_gizmoAction.value()){
                    case GizmoAction::SCALE_X:{
                        factors.x = factor;
                    }break;
                    case GizmoAction::SCALE_Y:{
                        factors.y = factor;
                    }break;
                    case GizmoAction::SCALE_Z:{
                        factors.z = factor;
                    }break;
                }

                delta = glm::scale(glm::mat4(1.0f), factors);

                std::cout << std::format("Scaling gizmo: {} distance: {}", toString(m_gizmoAction.value()), scalingDistance) << std::endl;
            }

            for(const auto& [id, initialWorldMatrix] : m_initialWorldMatricesOperatingAssets)
            {
                auto operatingAsset = m_operatingAssets.find(id);
                if(operatingAsset == m_operatingAssets.end()) continue;

                // Individual: cada objeto é seu próprio pivô (a translação da
                // world matrix inicial). Conjunto: o pivô comum congelado.
                glm::vec3 pivot = m_indiviualTransformApply
                    ? glm::vec3(initialWorldMatrix[3])
                    : m_groupPivot;

                glm::mat4 transformAroundPivot =
                        glm::translate(glm::mat4(1.0f), pivot)
                    *   delta
                    *   glm::translate(glm::mat4(1.0f), -pivot);

                operatingAsset->second->getTransform()->setWorldMatrix(
                    transformAroundPivot * initialWorldMatrix
                );

                // [D43] As cópias dos selecionados: o commit vai no lote do update.
                ThreadRegistry::current()->queueCommit(*operatingAsset->second);
            }
        }
    }

    // [DV-30, DV-34] Tarefa de setup da SceneThread (Fase 5, item 5,
    // antecipado; o configurer registra na Fase 7). Substitui a D66: o gizmo
    // nasce por comando a partir daqui, e não no setup do renderer.
    //   1. um create só, com o gizmo inteiro (Pedro, 2026-11-28: "Um create
    //      só"): a raiz com os clones das 9 peças como filhas. As peças já
    //      nascem filhas da raiz, sem encaixe. Cada clone leva o nome do slot
    //      ("Por nome") e o slot na frente do nome dos seus materiais ("Nome
    //      único por peça"), porque a factory acha o material pelo nome num
    //      mapa único da árvore toda. O create só enfileira (D68);
    //   2. find da cópia profunda da raiz, com espera. No mesmo flush, o create
    //      (passo 3) vem antes do find (passo 6); fora do flush, a SceneThread
    //      pode esperar o renderer (§3.2);
    //   3. cada peça é achada na cópia pelo nome do slot.
    // false = sem cena de overlay, ou o renderer parou antes de responder.
    bool createGizmo(SceneType* overlayScene) {
        if (m_initialized) return true;
        if (!overlayScene) return false;
        m_overlayScene = overlayScene;

        // Clones, para o m_parts ficar intacto como antes (o create da Scene
        // ainda clona a árvore para o comando).
        Asset3dData rootData("gizmo_root");
        std::vector<std::unique_ptr<MaterialData>> materials;
        for (size_t slot = 0; slot < SLOT_COUNT; ++slot) {
            if (!m_parts[slot].data) continue;
            const std::string slotName(toString(static_cast<GizmoAction>(slot)));
            const std::string prefix = slotName + "/";

            std::unique_ptr<Asset3dData> partData = m_parts[slot].data->clone();
            partData->name = slotName;

            // O materialName de cada mesh da peça, em qualquer profundidade.
            auto prefixMeshMaterials = [&prefix](auto& self, Asset3dData& node) -> void {
                if (node.isMesh()) {
                    auto& mesh = static_cast<MeshAsset3dData&>(node);
                    mesh.materialName = prefix + mesh.materialName;
                }
                for (auto& child : node.children) self(self, *child);
            };
            prefixMeshMaterials(prefixMeshMaterials, *partData);
            rootData.addChild(std::move(partData));

            for (const auto& material : m_parts[slot].materials) {
                if (!material) continue;
                std::unique_ptr<MaterialData> materialCopy = material->clone();
                materialCopy->name = prefix + materialCopy->name;
                materials.push_back(std::move(materialCopy));
            }
        }

        const int rootId = createPart(rootData, materials);

        // [R5] isDeleted() primeiro.
        std::future<CopyList> found = overlayScene->find([rootId](auto* asset) {
            return !asset->isDeleted() && asset->getId() == rootId;
        });

        CopyList copies;
        try {
            copies = found.get();
        } catch (const std::future_error&) {
            return false;   // [D54] o renderer parou: a promise foi quebrada
        }

        // A cópia da raiz chega profunda, com as peças (§3.10).
        for (std::unique_ptr<EngineThreadBounded>& copy : copies) {
            auto* node = dynamic_cast<NodeType*>(copy.get());
            if (!node) continue;
            copy.release();
            m_root.reset(node);
            break;
        }
        if (!m_root) return false;

        // As peças não ficam logo abaixo da raiz: a factory processa o dado da
        // raiz duas vezes, e elas ficam sob um nó intermediário "gizmo_root".
        // Por isso a busca pelo nome desce a árvore toda.
        auto findByName = [](auto& self, Node& node, const std::string& name) -> NodeType* {
            if (auto* instance = dynamic_cast<NodeType*>(&node); instance && instance->name == name) return instance;
            for (auto& child : node.children) {
                if (NodeType* match = self(self, *child, name)) return match;
            }
            return nullptr;
        };

        for (size_t slot = 0; slot < SLOT_COUNT; ++slot) {
            if (!m_parts[slot].data) continue;
            const std::string slotName(toString(static_cast<GizmoAction>(slot)));
            NodeType* part = findByName(findByName, *m_root, slotName);
            if (!part) continue;
            m_partIds[slot] = part->getId();

            // O mapa id-do-mesh → ação percorre a cópia: os ids são os dos originais.
            mapMeshesToAction(*part, static_cast<GizmoAction>(slot));
        }

        attachSelector(overlayScene, m_camera);
        m_initialized = true;
        return true;
    }

    // Id da peça na cena de overlay (contador do renderer, D51). -1 = peça
    // ausente ou ainda não criada.
    int getPartId(GizmoAction slot) const { return m_partIds[slot]; }

    // Cópia profunda da raiz do gizmo, com as 9 peças na subárvore: mexer no
    // transform dela move/rotaciona/escala o gizmo inteiro (o commit leva ao
    // original). Null antes do createGizmo.
    NodeType* getRoot() { return m_root.get(); }

    bool isReady() const { return m_initialized; }

    // Qual eixo/modo do gizmo o raio atinge, ou nullopt se nenhum.
    // O selector varre a cópia da raiz do gizmo, então só as 9 peças são
    // candidatas — e o hit é o de menor t (importa perto da origem, onde as
    // peças se cruzam).
    std::optional<GizmoAction> intersectGizmo(
        glm::vec3 currentCamLocation,
        glm::vec3 clickDirection,
        float /*coneHalfAngle*/
    )
    {
        if (!m_initialized || !m_selector || !m_root) return std::nullopt;

        // intersect() devolve o id do MESH (folha) atingido. O mapa liga esse id
        // à ação DIRETO — sem subir a hierarquia, então é imune a quantos níveis
        // a árvore tenha (peça sob o root, meshes achatados, nós intermediários).
        // [§3.9, DV-30] Sobre a cópia da raiz (com as peças), que a SceneThread
        // já tem: sem find nem espera. O cone era da fase larga, que não existe
        // aqui.
        const int hitId = m_selector->intersect(currentCamLocation, clickDirection, std::vector<NodeType*>{ m_root.get() });
        if (hitId < 0) return std::nullopt;

        auto it = m_meshToAction.find(hitId);
        if (it != m_meshToAction.end()) return it->second;

        return std::nullopt;
    }

    // Deslocamento ao longo do eixo indicado, em unidades de MUNDO.
    //
    // Algoritmo: ponto mais próximo entre duas retas (skew lines) — a reta do
    // raio da câmera e a reta INFINITA do eixo passando por objectPosition. É o
    // padrão para handle de eixo: não exige escolher um plano de arrasto e o
    // objeto acompanha o cursor naturalmente (o raio diverge com a distância,
    // então longe da câmera o mesmo pixel vale mais mundo — sem fator extra).
    //
    // O valor é ASSINADO e ABSOLUTO em relação a objectPosition: é o quanto o
    // objeto andaria para que sua origem ficasse no ponto do eixo mais próximo
    // do cursor. Para o objeto não "pular" para o cursor no primeiro frame, o
    // chamador guarda esse valor no mouse-down (grab offset) e aplica a
    // diferença: pos = pos0 + eixo * (atual - inicial).
    //
    // axis é a direção do eixo em mundo — use axisOf(action) para a ação atual.
    // axis e rayDirection podem vir com qualquer comprimento (getCameraRay
    // devolve escalado): ambos são normalizados aqui. Retorna 0 quando não há o
    // que calcular: eixo ou raio nulos, ou câmera olhando quase ao longo do
    // eixo (a solução explode; editores ignoram o update nesse caso, e o handle
    // está quase invisível de qualquer forma).
    float getDistanceOnAxis(
        const glm::vec3& axisDirection,
        const glm::vec3& startPosition,
        const glm::vec3& rayDirection,
        const glm::vec3& objectPosition
    ) const {
        constexpr float eps = 1e-8f;
        constexpr float parallelEps = 1e-4f;   // |sin(ângulo raio×eixo)|² mínimo

        const float axisLength = glm::length(axisDirection);
        if (axisLength < eps) return 0.0f;
        const glm::vec3 axis = axisDirection / axisLength;

        const float rayLength = glm::length(rayDirection);
        if (rayLength < eps) return 0.0f;
        const glm::vec3 ray = rayDirection / rayLength;

        // w0 = origem do raio relativa à origem do eixo
        const glm::vec3 w0 = startPosition - objectPosition;
        const float b = glm::dot(ray, axis);
        const float d = glm::dot(ray, w0);
        const float e = glm::dot(axis, w0);

        // denom = 1 - cos² = sin² do ângulo entre o raio e o eixo
        const float denom = 1.0f - b * b;
        if (std::abs(denom) < parallelEps) return 0.0f;

        return (e - b * d) / denom;
    }

    // Ângulo (em GRAUS) do cursor em torno do eixo de rotação — o análogo
    // rotacional de getDistanceOnAxis. O eixo de rotação passa por
    // objectPosition (centro = posição do gizmo/objeto); o cursor é projetado no
    // PLANO que passa por objectPosition com normal = eixo (interseção do raio
    // com esse plano), e o ângulo é medido nesse plano.
    //
    // Mesmo molde de getDistanceOnAxis: STATELESS e ABSOLUTO. Retorna o ângulo
    // bruto em (-180, 180]. O chamador guarda o valor do mouse-down (grab
    // offset) e aplica a diferença — e, para giro CONTÍNUO além de ±180°, precisa
    // DESENROLAR por conta própria (acumular, entre frames, o menor delta e
    // somar): stateless, este método não consegue detectar a volta sozinho.
    //
    // Retorna NaN quando não há ângulo válido (o análogo do "return 0" do drag,
    // mas 0° é ângulo legítimo, então usa-se NaN): eixo/raio nulos, cursor sobre
    // o centro, ou raio quase PARALELO ao plano (olhando o anel "de lado" — a
    // degeneração da rotação). O chamador deve checar std::isnan e pular o frame.
    float getAngleOnAxisOnDegrees(
        const glm::vec3& axisDirection,
        const glm::vec3& startPosition,
        const glm::vec3& rayDirection,
        const glm::vec3& objectPosition
    ) const {
        constexpr float eps = 1e-8f;
        constexpr float parallelEps = 1e-4f;   // |cos(ângulo raio×plano)| mínimo
        const float nan = std::numeric_limits<float>::quiet_NaN();

        const float axisLength = glm::length(axisDirection);
        if (axisLength < eps) return nan;
        const glm::vec3 axis = axisDirection / axisLength;

        const float rayLength = glm::length(rayDirection);
        if (rayLength < eps) return nan;
        const glm::vec3 ray = rayDirection / rayLength;

        // Interseção raio × plano (normal = axis, passando por objectPosition).
        // denom = cos do ângulo entre o raio e a normal; ~0 = raio paralelo ao
        // plano (anel visto de lado) → sem interseção estável.
        const float denom = glm::dot(ray, axis);
        if (std::abs(denom) < parallelEps) return nan;

        const float t = glm::dot(objectPosition - startPosition, axis) / denom;
        const glm::vec3 hit = startPosition + t * ray;
        const glm::vec3 v = hit - objectPosition;   // vetor no plano, do centro ao cursor
        if (glm::length(v) < eps) return nan;

        // Frame de referência no plano: u, w perpendiculares a axis e entre si.
        // Escolhe o eixo de mundo MENOS alinhado com axis para o cross não
        // degenerar. O zero-referência do ângulo é arbitrário (só o delta
        // importa), então qualquer frame consistente serve.
        const float ax = std::abs(axis.x), ay = std::abs(axis.y), az = std::abs(axis.z);
        const glm::vec3 world =
            (ax <= ay && ax <= az) ? glm::vec3(1, 0, 0)
          : (ay <= az)             ? glm::vec3(0, 1, 0)
          :                          glm::vec3(0, 0, 1);
        const glm::vec3 u = glm::normalize(glm::cross(axis, world));
        const glm::vec3 w = glm::cross(axis, u);    // unitário (axis, u unitários e ⟂)

        return glm::degrees(std::atan2(glm::dot(v, w), glm::dot(v, u)));
    }

    TransformType* getGizmoTransform(){
        return m_root.get()->getTransform();
    }

    // Fator de escala para o gizmo ter tamanho aparente constante na tela
    // (opção 1: escala linear pela distância à câmera). Aplicar no root.
    //
    // size = altura desejada como FRAÇÃO da altura da viewport (0..1). Ex.: 0.2
    // → o gizmo ocupa ~20% da altura da tela, a qualquer distância.
    //
    // Matemática: à distância d da câmera, a altura de mundo visível é
    // 2·d·tan(fov/2); a fração `size` dela é a altura de mundo que o gizmo deve
    // ter. O retorno É essa altura de mundo — vale como fator DESDE QUE o gizmo
    // seja autorado a 1 unidade de altura (root em escala 1 = 1 unidade). Se os
    // modelos tiverem outra altura nativa, o fator sai proporcional a ela.
    //
    // d é a distância euclidiana câmera↔root (aproximação padrão da opção 1; o
    // refino exato usaria a profundidade projetada — ver memória dos algoritmos).
    // Sem câmera/root ainda → 1 (escala neutra).
    float calcGizmoScaleFactor(float size) const {
        if (!m_camera || !m_root) return 1.0f;

        const glm::vec3 cameraPosition = m_camera->getTransform()->getPosition();
        const glm::vec3 gizmoPosition  = m_root->getTransform()->getPosition();

        const float distance = glm::length(gizmoPosition - cameraPosition);
        const float halfFov  = m_camera->getFieldOfViewInRadians() * 0.5f;

        return size * 2.0f * distance * std::tan(halfFov);
    }

    // A CÓPIA da câmera da cena 3D (§3.10), em tipo AGNÓSTICO: a base a usa via
    // contrato (getFieldOfViewInRadians, matrizes, posição pelo world).
    // Buscada na tarefa de setup da SceneThread (Fase 5, item 5) e emprestada.
    void setCamera(CameraAsset3dInstance<TransformType>* camera) { m_camera = camera; }

    float m_gizTargetSizeOnScreen = 0.3;

    // [§3.9] As cópias dos selecionados, entregues pelo callback da seleção
    // (na SceneThread).
    void setOperatingAssets(std::vector<Asset3dInstance<TransformType>*> assets)
    {
        m_operatingAssets.clear();
        m_initialWorldMatricesOperatingAssets.clear();
        for(Asset3dInstance<TransformType>* instance : assets)
        {
            m_operatingAssets.emplace(instance->getId(), instance);
            m_initialWorldMatricesOperatingAssets.emplace(instance->getId(), instance->getTransform()->getWorldMatrix());
        }

        // [§3.9, passo 6; DV-33] O gizmo se posiciona no ponto médio dos objetos
        // recebidos (Pedro: "O próprio gizmo"), na cópia da raiz, e a comita no
        // lote do update. Seleção vazia: fica onde está, como na main de antes.
        if (m_root && !m_operatingAssets.empty())
        {
            std::vector<glm::vec3> positions;
            positions.reserve(m_operatingAssets.size());
            for(const auto& [id, instance] : m_operatingAssets)
            {
                positions.push_back(instance->getTransform()->getPosition(true));
            }

            getGizmoTransform()->setPosition(MathUtils::centroid(positions));
            ThreadRegistry::current()->queueCommit(*m_root);
        }
    }

    // false = transformar em relação ao centro do CONJUNTO (objetos orbitam o
    // pivô comum na rotação e se afastam/aproximam dele na escala).
    // true  = cada objeto em relação ao próprio centro.
    bool getIndiviualTransformApply() { return m_indiviualTransformApply; }
    void setIndiviualTransformApply(bool indiviualTransformApply) { m_indiviualTransformApply = indiviualTransformApply; }

    std::optional<GizmoAction> getCurrentGizmoAction(){
        return m_gizmoAction;
    }

protected:
    // Mapeia todos os meshes descendentes de `node` → `action`. Recursivo, então
    // aceita peça com um mesh, vários meshes, ou meshes sob nós intermediários.
    void mapMeshesToAction(Node& node, GizmoAction action) {
        // Os elos da árvore são Node; isMesh/getId só existem no Asset3dInstance.
        if (auto* instance = dynamic_cast<NodeType*>(&node); instance && instance->isMesh()) {
            m_meshToAction[instance->getId()] = action;
        }
        for (auto& child : node.children) {
            mapMeshesToAction(*child, action);
        }
    }

    // Instancia e configura o selector do gizmo; chamado pelo createGizmo. O
    // picking das peças usa só a sobrecarga sobre as cópias (§3.9): a cena e a
    // câmera ligadas aqui não entram nele.
    void attachSelector(SceneType* overlayScene, CameraAsset3dInstance<TransformType>* camera) {
        m_overlayScene = overlayScene;
        m_selector = std::make_unique<SelectorType>();
        m_selector->attachTo(overlayScene);
        m_selector->setCamera(camera);
    }

    std::array<int, SLOT_COUNT> m_partIds;

    // Mapa id-do-mesh (folha) → ação, construído uma vez após a instanciação.
    // Consultado pelo intersectGizmo no lugar de subir a hierarquia.
    std::unordered_map<int, GizmoAction> m_meshToAction;
    bool m_initialized = false;

    // Cópia profunda da raiz do gizmo, com as peças na subárvore (o find do
    // createGizmo). O original é da cena de overlay do renderer.
    std::unique_ptr<NodeType> m_root;

    // [DV-30] Os 9 modelos (dados), entregues no construtor.
    std::array<GizmoPart, SLOT_COUNT> m_parts;

    // [D43] A última escala da raiz mandada no lote (só comita quando muda).
    std::optional<glm::vec3> m_committedGizmoScale;

    // Picking dos eixos: vive aqui (e não na classe concreta) porque o selector
    // é agnóstico — só precisa dos dois tipos do template.
    std::unique_ptr<SelectorType> m_selector;
    SceneType* m_overlayScene = nullptr;

    // [DV-43] Cópia da câmera da cena 3D, emprestada da navegação, que a possui.
    // Agnóstica.
    CameraAsset3dInstance<TransformType>* m_camera = nullptr;

    glm::vec3 m_currentCamPosition { glm::vec3(0, 0, 0) }; 
    glm::vec3 m_currentCamRay { glm::vec3(0, 0, 0) } ;

    glm::vec3 m_initialGizmoScale;
    glm::vec3 m_initialBoundingBoxExtension;

    std::map<int, Asset3dInstance<TransformType>*> m_operatingAssets;

    // Snapshot do início do drag: a world matrix carrega posição, rotação e
    // escala de uma vez, e o delta é aplicado sobre ela (world' = M · world0).
    std::map<int, glm::mat4> m_initialWorldMatricesOperatingAssets;

    // Pivô do conjunto, congelado no início do drag (centroid das posições).
    glm::vec3 m_groupPivot { glm::vec3(0, 0, 0) };

    bool m_indiviualTransformApply = false;

    glm::vec3 startingGizmoLocation;
    // glm::vec3 startingDragginObjectLocation;
    glm::quat startingTurningObjectRotation;
    glm::vec3 startingSizeObjectScale;
    float startingDraggingDistance;
    float startingTurningAngle;
    float startingScaleFactorDistance;

    glm::vec2 m_currentPixel { glm::vec2(0, 0) };

    // [DV-30, DV-34] Criação por comando: o create da cena de overlay só
    // enfileira (D68), e a classe concreta conhece o transform do backend.
    // Chamado uma vez pelo createGizmo, com a árvore do gizmo inteiro (Pedro:
    // "Reusar o createPart"). Devolve o id pré-alocado da raiz.
    virtual int createPart(const Asset3dData& data, const std::vector<std::unique_ptr<MaterialData>>& materials) = 0;

    // [§3.10] O tamanho da view vem da cópia do ViewportConfig, que é do backend.
    virtual glm::vec2 viewportSize() const = 0;

private:
    // [DV-30] O cálculo do MeshAsset3dInstance::getCompleteBoundingBox: a AABB
    // {min, max} de todos os meshes descendentes, no espaço local do nó. A raiz
    // que vem da factory não é mesh, então o método dela não está disponível.
    static std::vector<glm::vec3> completeBoundingBox(NodeType& node) {
        const glm::mat4 invNodeWorld = glm::inverse(node.getWorldMatrix());
        glm::vec3 mn(0.0f), mx(0.0f);
        bool hasGeometry = false;
        accumulateLocalBounds(node, invNodeWorld, mn, mx, hasGeometry);
        return { mn, mx };
    }

    static void accumulateLocalBounds(
        Node& node, const glm::mat4& invNodeWorld,
        glm::vec3& mn, glm::vec3& mx, bool& hasGeometry
    ) {
        if (auto* mesh = dynamic_cast<MeshAsset3dInstance<TransformType>*>(&node)) {
            const std::vector<glm::vec3> bounds = mesh->getBoundingBox();
            if (bounds.size() >= 2) {
                // transform do mesh relativa ao nó consultado
                const glm::mat4 rel = invNodeWorld * mesh->getWorldMatrix();
                // 8 cantos da AABB local do mesh → espaço do nó consultado
                for (int i = 0; i < 8; ++i) {
                    const glm::vec3 corner(
                        (i & 1) ? bounds[1].x : bounds[0].x,
                        (i & 2) ? bounds[1].y : bounds[0].y,
                        (i & 4) ? bounds[1].z : bounds[0].z);
                    const glm::vec3 lc = glm::vec3(rel * glm::vec4(corner, 1.0f));
                    if (!hasGeometry) { mn = mx = lc; hasGeometry = true; }
                    else { mn = glm::min(mn, lc); mx = glm::max(mx, lc); }
                }
            }
        }
        for (auto& child : node.children) {
            accumulateLocalBounds(*child, invNodeWorld, mn, mx, hasGeometry);
        }
    }
};

namespace gizmo {
    
    static GizmoParts buildGizmoParts(
            Asset3dImporter* importer, 
            std::string gizmoPartPathMovX,
            std::string gizmoPartPathMovY,
            std::string gizmoPartPathMovZ,
            std::string gizmoPartPathRotX,
            std::string gizmoPartPathRotY,
            std::string gizmoPartPathRotZ,
            std::string gizmoPartPathScaleX,
            std::string gizmoPartPathScaleY,
            std::string gizmoPartPathScaleZ
        ){
        //MOVE X
        //----------------------------------------------------------------------------
        auto gizmoPartXMoveMeshData = std::make_unique<Asset3dData>();
        std::vector<std::unique_ptr<MaterialData>> gizmoPartXMoveMaterials;

        if (!importer->import(
            gizmoPartPathMovX
            , *gizmoPartXMoveMeshData, gizmoPartXMoveMaterials)) {
            //TODO: ESTOURAR ERRO INFORMATIVO
        }

        //MOVE Y
        //----------------------------------------------------------------------------
        auto gizmoPartYMoveMeshData = std::make_unique<Asset3dData>();
        std::vector<std::unique_ptr<MaterialData>> gizmoPartYMoveMaterials;

        if (!importer->import(
            gizmoPartPathMovY
            , *gizmoPartYMoveMeshData, gizmoPartYMoveMaterials)) {
            //TODO: ESTOURAR ERRO INFORMATIVO
        }

        //MOVE Z
        //----------------------------------------------------------------------------
        auto gizmoPartZMoveMeshData = std::make_unique<Asset3dData>();
        std::vector<std::unique_ptr<MaterialData>> gizmoPartZMoveMaterials;

        if (!importer->import(
            gizmoPartPathMovZ
            , *gizmoPartZMoveMeshData, gizmoPartZMoveMaterials)) {
            //TODO: ESTOURAR ERRO INFORMATIVO
        }

        //ROTATE X
        //----------------------------------------------------------------------------
        auto gizmoPartXRotateMeshData = std::make_unique<Asset3dData>();
        std::vector<std::unique_ptr<MaterialData>> gizmoPartXRotateMaterials;

        if (!importer->import(
            gizmoPartPathRotX
            , *gizmoPartXRotateMeshData, gizmoPartXRotateMaterials)) {
            //TODO: ESTOURAR ERRO INFORMATIVO
        }

        //ROTATE Y
        //----------------------------------------------------------------------------
        auto gizmoPartYRotateMeshData = std::make_unique<Asset3dData>();
        std::vector<std::unique_ptr<MaterialData>> gizmoPartYRotateMaterials;

        if (!importer->import(
            gizmoPartPathRotY
            , *gizmoPartYRotateMeshData, gizmoPartYRotateMaterials)) {
            //TODO: ESTOURAR ERRO INFORMATIVO
        }

        //ROTATE Z
        //----------------------------------------------------------------------------
        auto gizmoPartZRotateMeshData = std::make_unique<Asset3dData>();
        std::vector<std::unique_ptr<MaterialData>> gizmoPartZRotateMaterials;

        if (!importer->import(
            gizmoPartPathRotZ
            , *gizmoPartZRotateMeshData, gizmoPartZRotateMaterials)) {
            //TODO: ESTOURAR ERRO INFORMATIVO
        }

        //SCALE X
        //----------------------------------------------------------------------------
        auto gizmoPartXScaleMeshData = std::make_unique<Asset3dData>();
        std::vector<std::unique_ptr<MaterialData>> gizmoPartXScaleMaterials;

        if (!importer->import(
            gizmoPartPathScaleX
            , *gizmoPartXScaleMeshData, gizmoPartXScaleMaterials)) {
            //TODO: ESTOURAR ERRO INFORMATIVO
        }

        //SCALE Y
        //----------------------------------------------------------------------------
        auto gizmoPartYScaleMeshData = std::make_unique<Asset3dData>();
        std::vector<std::unique_ptr<MaterialData>> gizmoPartYScaleMaterials;

        if (!importer->import(
            gizmoPartPathScaleY
            , *gizmoPartYScaleMeshData, gizmoPartYScaleMaterials)) {
            //TODO: ESTOURAR ERRO INFORMATIVO
        }

        //SCALE Z
        //----------------------------------------------------------------------------
        auto gizmoPartZScaleMeshData = std::make_unique<Asset3dData>();
        std::vector<std::unique_ptr<MaterialData>> gizmoPartZScaleMaterials;

        if (!importer->import(
            // "C:/Users/pixqu/Downloads/transform_gizmo (1)/gizmo_scale_z.fbx"
            gizmoPartPathScaleZ
            , *gizmoPartZScaleMeshData, gizmoPartZScaleMaterials)) {
            //TODO: ESTOURAR ERRO INFORMATIVO
        }
        
        // GizmoParts é move-only (Asset3dData não é copiável nem movível): a posse
        // dos dados passa para o sistema.
        return {
            //MOVE
            {std::move(gizmoPartXMoveMeshData), std::move(gizmoPartXMoveMaterials)},
            {std::move(gizmoPartYMoveMeshData), std::move(gizmoPartYMoveMaterials)},
            {std::move(gizmoPartZMoveMeshData), std::move(gizmoPartZMoveMaterials)},
            //ROTATE
            {std::move(gizmoPartXRotateMeshData), std::move(gizmoPartXRotateMaterials)},
            {std::move(gizmoPartYRotateMeshData), std::move(gizmoPartYRotateMaterials)},
            {std::move(gizmoPartZRotateMeshData), std::move(gizmoPartZRotateMaterials)},
            //SCALE
            {std::move(gizmoPartXScaleMeshData), std::move(gizmoPartXScaleMaterials)},
            {std::move(gizmoPartYScaleMeshData), std::move(gizmoPartYScaleMaterials)},
            {std::move(gizmoPartZScaleMeshData), std::move(gizmoPartZScaleMaterials)}
        };

    }

}// namespoace lite::gizmo

} // namespace lite
