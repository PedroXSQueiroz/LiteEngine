#pragma once

#include <filament/data/assets/FilamentAsset3dTransform.h>

#include <optional>

#include <glm/glm.hpp>

namespace lite {

// [DECISAO D50] Transform das CÓPIAS. Nunca toca o TransformManager.
//   - Nasce no copy(), NA DONA, com o retrato do nó (o único lugar onde ele pode
//     ser lido sem corrida); depois vive na thread que recebeu a cópia.
//   - Fica no próprio m_transform da cópia, então o getTransform() funciona sem
//     condicional (R25).
//   - Mundo do pai = o transform do pai COPIADO (encadeamento, setParent) ou, no
//     nó do topo da subárvore copiada, o retrato parentWorld [R26].
class TransientTransform : public FilamentAsset3dTransform {
public:
    // parentWorld: o mundo do pai do original. Só vale enquanto nenhum pai
    // copiado for ligado pelo setParent (o encadeamento tem precedência).
    TransientTransform(const glm::mat4& local, std::optional<glm::mat4> parentWorld)
        : m_local(local)
        , m_parentWorld(parentWorld) {}

    // [DV-16] Posição, rotação e escala: os setters reaproveitam o
    // modifyComponent da base, e os getters, os getters da base. Os dois só
    // passam pelos 4 métodos de matriz abaixo (virtuais), então operam sobre
    // m_local.
    void setPosition(const glm::vec3& position, bool isWorldSpace = false) override {
        modifyComponent(&position, nullptr, nullptr, isWorldSpace);
    }
    glm::vec3 getPosition(bool isWorldSpace = false) override {
        return FilamentAsset3dTransform::getPosition(isWorldSpace);
    }

    void setRotation(const glm::quat& rotation, bool isWorldSpace = false) override {
        modifyComponent(nullptr, &rotation, nullptr, isWorldSpace);
    }
    glm::quat getRotation(bool isWorldSpace = false) override {
        return FilamentAsset3dTransform::getRotation(isWorldSpace);
    }

    void setScale(const glm::vec3& scale, bool isWorldSpace = false) override {
        modifyComponent(nullptr, nullptr, &scale, isWorldSpace);
    }
    glm::vec3 getScale(bool isWorldSpace = false) override {
        return FilamentAsset3dTransform::getScale(isWorldSpace);
    }

    // Matriz: sobre m_local, sem TransformManager.
    //   mundo do pai = (m_parent ? m_parent->getWorldMatrix() : m_parentWorld.value_or(I))
    //   getWorldMatrix() = mundo do pai × m_local
    //   setWorldMatrix(M): m_local = inverse(mundo do pai) × M
    void setLocalMatrix(const glm::mat4& matrix) override {
        m_local = matrix;
    }
    void setWorldMatrix(const glm::mat4& matrix) override {
        const glm::mat4 parentWorld = m_parent ? m_parent->getWorldMatrix() : m_parentWorld.value_or(glm::mat4(1.0f));
        m_local = glm::inverse(parentWorld) * matrix;
    }
    glm::mat4 getLocalMatrix() override {
        return m_local;
    }
    glm::mat4 getWorldMatrix() override {
        const glm::mat4 parentWorld = m_parent ? m_parent->getWorldMatrix() : m_parentWorld.value_or(glm::mat4(1.0f));
        return parentWorld * m_local;
    }

    // [R25] Guarda o transform do pai COPIADO, para o encadeamento [R26].
    // [DV-18] O m_parent não é const porque os getters de Asset3dTransform não
    // são const; o const_cast fica só aqui, já que a interface recebe const.
    bool setParent(const Asset3dTransform* parentTransform) override {
        m_parent = const_cast<Asset3dTransform*>(parentTransform);
        return true;
    }

private:
    glm::mat4 m_local;
    std::optional<glm::mat4> m_parentWorld;     // só vale no topo
    Asset3dTransform* m_parent = nullptr;       // o transform transitório do pai copiado
};

} // namespace lite
