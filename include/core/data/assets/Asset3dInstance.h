#pragma once

#include <string>
#include <vector>
#include <memory>
#include <optional>

#include <glm/glm.hpp>
#include <core/concepts/TransformConcept.h>
#include <core/data/assets/Node.h>
#include <core/threading/EngineThread.h>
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

    // Raiz criada pelo create: registra com o id pré-alocado [D51, DV-06].
    Asset3dInstance(EngineThread* ownerThread, int id, std::unique_ptr<Transform> transform)
        : EngineThreadBounded(ownerThread, id)
        , m_transform(std::move(transform)) {}

    virtual ~Asset3dInstance() = default;

    // Node identification
    std::string name;

    // [D51, DV-12] O id é o da EngineThreadBounded (getId() vem da base): o
    // contador da thread dona dá um id a todo nó registrado; a raiz criada pelo
    // create entra com o id pré-alocado (chave de m_3dInstances).

    // [DECISAO D52] Scene dona; o find filtra por ela. É const void* porque o
    // Asset3dInstance não consegue nomear o tipo Scene<...> (template circular)
    // e o FindCommand::sceneFilter também é const void* (DV-14; tipo a rever).
    // Preenchida pela Scene na instanciação, na raiz e nos filhos. Fica nula
    // fora de uma Scene e nas cópias. O flush a lê pelo virtual da base (DV-04).
    const void* getOwnerScene() const override { return m_ownerScene; }
    void setOwnerScene(const void* scene) { m_ownerScene = scene; }

    // [D58; DV-55] Os acessores de estado verificam o acesso em Debug
    // (LITE_CHECK_ACCESS): afinidade e deleção.

    // Transform access (implementation provides concrete transform)
    Transform* getTransform() { LITE_CHECK_ACCESS(); return m_transform.get(); }
    const Transform* getTransform() const { LITE_CHECK_ACCESS(); return m_transform.get(); }

    // Convenience methods that delegate to transform
    glm::mat4 getLocalMatrix() const {
        LITE_CHECK_ACCESS();
        return m_transform ? m_transform->getLocalMatrix() : glm::mat4(1.0f);
    }
    glm::mat4 getWorldMatrix() const {
        LITE_CHECK_ACCESS();
        return m_transform ? m_transform->getWorldMatrix() : glm::mat4(1.0f);
    }
    void setLocalMatrix(const glm::mat4& matrix) {
        LITE_CHECK_ACCESS();
        if (m_transform) m_transform->setLocalMatrix(matrix);
    }

    // Hierarquia (parent/children/addChild) vive em Node.

    // [DV-31] Id do pai como dado (Pedro, 2026-11-17). No original: o pai real
    // (nenhum, se for raiz). Na cópia: o pai copiado ao qual ela está ligada
    // (addChild) ou, no topo da cópia, o id que veio do original, porque os
    // ancestrais não são copiados (R26). A cópia da cópia (commitAsync, lote)
    // o carrega, e o applyChanges o compara com o do original.
    std::optional<int> getParentId() const {
        LITE_CHECK_ACCESS();
        if (const auto* parentBounded = dynamic_cast<const EngineThreadBounded*>(parent)) {
            return parentBounded->getId();
        }
        return m_parentId;
    }

    // Type identification
    virtual bool isMesh() const { return false; }

    // Visibility control
    virtual void setVisible(bool visible) { LITE_CHECK_ACCESS(); m_visible = visible; }
    virtual bool isVisible() const { LITE_CHECK_ACCESS(); return m_visible; }
    
protected:
    // Cópia [D15/D50]: nome e visível (transitório); o id vem da base; o id do
    // pai vai como dado (DV-31). O TransientTransform e os filhos copiados
    // ficam com o copy() da classe concreta (backend).
    Asset3dInstance(const Asset3dInstance& original, CopyTag tag)
        : EngineThreadBounded(original, tag)
        , name(original.name)
        , m_visible(original.m_visible)
        , m_parentId(original.getParentId()) {}

    // [DV-31] O parent aplicado no applyChanges (Pedro, 2026-11-17). Roda na
    // dona, no passo 3 do flush, chamado pelo applyChanges da classe concreta.
    // Se o id do pai da cópia difere do pai do original, procura o pai real
    // pelo id na thread dona e transfere a posse: o nó sai do children do pai
    // antigo e entra no children do novo pai. O backend é parenteado pelo
    // setParent do transform. Trocar o pai de uma raiz ficou INDEFINIDO (DV-35).
    void applyParentChange(const Asset3dInstance& changed) {
        const std::optional<int> wanted = changed.getParentId();
        if (wanted == getParentId()) return;

        // INDEFINIDO: desligar o pai, com a cópia sem pai e o original com pai (ver DESVIOS.md)
        if (!wanted) return;

        // O correspondente real na thread original. Os ids são do contador da
        // thread dona (D51), então o pai precisa estar nela.
        // INDEFINIDO: pai em outra thread, já marcado para deleção, o próprio nó ou um descendente dele (ver DESVIOS.md)
        auto* newParent = dynamic_cast<Asset3dInstance*>(getOwnerThread()->findObject(*wanted));
        if (!newParent || newParent->isDeleted() || isSelfOrDescendant(newParent)) return;

        if (!releaseFromOwner()) return;

        newParent->addChild(this);   // o Node assume a posse e liga o parent
        if (m_transform && newParent->getTransform()) {
            m_transform->setParent(newParent->getTransform());
        }
    }

    std::unique_ptr<Transform> m_transform;
    bool m_visible = true;

private:
    // [DV-31, DV-35] Solta este nó do children do pai antigo, sem destruí-lo;
    // a posse passa a quem chamou (o applyParentChange, que o entrega ao novo
    // pai). Sem pai, não solta. true = soltou.
    bool releaseFromOwner() {
        if (parent) {
            std::vector<std::unique_ptr<Node>>& siblings = parent->children;
            for (auto it = siblings.begin(); it != siblings.end(); ++it) {
                if (it->get() == static_cast<Node*>(this)) {
                    it->release();   // a posse sai do pai antigo sem destruir o nó
                    siblings.erase(it);
                    parent = nullptr;
                    return true;
                }
            }
            return false;
        }

        // INDEFINIDO: trocar o pai de uma raiz, que é da Scene, ou de um nó fora de uma Scene e sem pai (ver DESVIOS.md)
        return false;   // o applyChanges ignora a troca
    }

    // [DV-31] O novo pai não pode ser o próprio nó nem um descendente dele:
    // isso fecharia um ciclo na árvore.
    bool isSelfOrDescendant(const Node* node) const {
        for (const Node* current = node; current; current = current->parent) {
            if (current == static_cast<const Node*>(this)) return true;
        }
        return false;
    }

    const void* m_ownerScene = nullptr;

    // [DV-31] Só nas cópias: o id do pai que veio do original (ou da cópia de
    // origem). Nos originais fica vazio, e vale o parent real.
    std::optional<int> m_parentId;
};

} // namespace lite
