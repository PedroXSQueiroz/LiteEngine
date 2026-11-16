#pragma once

#include <core/data/assets/MeshAsset3dInstance.h>
#include <filament/data/assets/FilamentAsset3dTransform.h>

#include <filament/Engine.h>
#include <filament/Scene.h>
#include <filament/VertexBuffer.h>
#include <filament/IndexBuffer.h>
#include <filament/MaterialInstance.h>
#include <utils/Entity.h>

#include <glm/glm.hpp>
#include <vector>

namespace lite {

// Filament-specific mesh instance (GPU resources for a single mesh)
class FilamentMeshAsset3dInstance : public MeshAsset3dInstance<FilamentAsset3dTransform> {
public:
    
    FilamentMeshAsset3dInstance(EngineThread* ownerThread, filament::Engine* engine, filament::Scene* scene);

    ~FilamentMeshAsset3dInstance() override = default;

    // [D50/R19] Na cópia, o visível é transitório: não chama o setLayerMask.
    void setVisible(bool visible) override;

    // [D15/D50] Cópia profunda, na dona: este nó, com o TransientTransform e
    // os arrays de geometria (D56), e os descendentes, ligados pelo setParent
    // (DV-15).
    std::unique_ptr<EngineThreadBounded> copy() const override;

    // [D37] Aplica na dona o nome, o local e o visível da cópia, comparando
    // antes. Não aplica os filhos nem a geometria.
    void applyChanges(const EngineThreadBounded& src, const FlushAccess&) override;

    // Geometry access (MeshAsset3dInstance interface)
    std::vector<glm::vec3> getVertex() const override;
    std::vector<glm::vec3> getNormals() const override;
    std::vector<int64_t> getIndex() const override;
    std::vector<glm::vec2> getUVS(int index) const override;
    std::vector<glm::vec3> getBoundingBox() override;
    void setBoundingBox(const std::vector<glm::vec3>& bounds) override;
    std::vector<glm::vec3> calcBoundingBox() const override;

    // Geometria no lado da CPU (wireframe, picking e Salvar), preenchida pela
    // factory na instanciação. Só sai pelos getters (DV-19).
    void setGeometry(
        const std::vector<glm::vec3>& positions,
        const std::vector<glm::vec3>& normals,
        const std::vector<uint32_t>& indices
    );

    // Initialize transform after entity is created
    void initializeTransform(utils::Entity entity);

    // Filament resources for this mesh
    utils::Entity getEntity() const { return m_entity; }
    filament::VertexBuffer* vertexBuffer = nullptr;
    filament::IndexBuffer* indexBuffer = nullptr;
    filament::MaterialInstance* materialInstance = nullptr;

    glm::vec3 boundsMin = glm::vec3(0.0f);
    glm::vec3 boundsMax = glm::vec3(0.0f);

    // Access to engine/scene for operations
    filament::Engine* getEngine() const { return m_engine; }
    filament::Scene* getScene() const { return m_scene; }
    utils::Entity getFilamentEntity() const { return m_entity; }

protected:
    // Cópia: a geometria é copiada (D56) e a entidade é só um número (R19).
    // Buffers, material, engine e filament::Scene não vão para a cópia.
    FilamentMeshAsset3dInstance(const FilamentMeshAsset3dInstance& original, CopyTag tag);

private:
    filament::Engine* m_engine;
    filament::Scene* m_scene;
    utils::Entity m_entity;
    bool m_boundsSet = false;

    // Geometria no lado da CPU [DV-19]: era pública (cpuPositions, cpuNormals,
    // cpuIndices); agora só sai pelos getters.
    std::vector<glm::vec3> m_positions;
    std::vector<glm::vec3> m_normals;
    std::vector<uint32_t> m_indices;
};

} // namespace lite
