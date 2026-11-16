#pragma once

#include <string>
#include <vector>
#include <memory>

#include <glm/glm.hpp>
#include <core/concepts/TransformConcept.h>
#include <core/data/assets/Node.h>
#include <core/threading/EngineThreadBounded.h>

namespace lite {

// Base class for instantiated 3D asset nodes (GPU resources)
// This IS the node - mirrors Asset3dData hierarchy
// [DECISAO D3/D62] Objeto de runtime: a EngineThreadBounded é base do
// Asset3dInstance; o Node é só o elo da árvore (pai e filhos).
template<TransformConcept Transform>
class Asset3dInstance: public Node, public EngineThreadBounded {
public:

    using TransformType = Transform;

    // Original: recebe a thread dona e se registra nela [D62].
    explicit Asset3dInstance(EngineThread* ownerThread)
        : EngineThreadBounded(ownerThread) {}

    Asset3dInstance(EngineThread* ownerThread, std::unique_ptr<Transform> transform)
        : EngineThreadBounded(ownerThread)
        , m_transform(std::move(transform)) {}

    virtual ~Asset3dInstance() = default;

    // Node identification
    std::string name;

    // Id no espaço de numeração da Scene (o mesmo usado como chave de
    // m_3dInstances para a raiz). -1 = sem id: nó fora de cena (ex.: câmera do
    // renderer) ou filho de asset criado sem deepIds.
    // A atribuição é responsabilidade exclusiva da Scene (create/instantiate).
    // [DV-12] Até a Fase 3, quando sai o m_lastId, convive com o id da
    // EngineThreadBounded (contador da thread dona, D51): este getId esconde o
    // da base, e a cópia leva este id.
    int getId() const { return m_id; }
    void setId(int id) { m_id = id; }

    // [DECISAO D52] Scene dona; o find filtra por ela. É const void* porque o
    // Asset3dInstance não consegue nomear o tipo Scene<...> (template circular)
    // e o FindCommand::sceneFilter também é const void* (DV-14; tipo a rever).
    // Preenchida pela Scene na instanciação, na raiz e nos filhos. Fica nula
    // fora de uma Scene e nas cópias.
    const void* getOwnerScene() const { return m_ownerScene; }
    void setOwnerScene(const void* scene) { m_ownerScene = scene; }

    // Transform access (implementation provides concrete transform)
    Transform* getTransform() { return m_transform.get(); }
    const Transform* getTransform() const { return m_transform.get(); }

    // Convenience methods that delegate to transform
    glm::mat4 getLocalMatrix() const {
        return m_transform ? m_transform->getLocalMatrix() : glm::mat4(1.0f);
    }
    glm::mat4 getWorldMatrix() const {
        return m_transform ? m_transform->getWorldMatrix() : glm::mat4(1.0f);
    }
    void setLocalMatrix(const glm::mat4& matrix) {
        if (m_transform) m_transform->setLocalMatrix(matrix);
    }

    // Hierarquia (parent/children/addChild) vive em Node.

    // Type identification
    virtual bool isMesh() const { return false; }

    // Visibility control
    virtual void setVisible(bool visible) { m_visible = visible; }
    virtual bool isVisible() const { return m_visible; }
    
protected:
    // Cópia [D15/D50]: nome, visível (transitório) e id da Scene. O
    // TransientTransform e os filhos copiados ficam com o copy() da classe
    // concreta (backend).
    Asset3dInstance(const Asset3dInstance& original, CopyTag tag)
        : EngineThreadBounded(original, tag)
        , name(original.name)
        , m_visible(original.m_visible)
        , m_id(original.m_id) {}

    std::unique_ptr<Transform> m_transform;
    bool m_visible = true;
    int m_id = -1;

private:
    const void* m_ownerScene = nullptr;
};

} // namespace lite
