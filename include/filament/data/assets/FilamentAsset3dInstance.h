#pragma once

#include <core/data/assets/Asset3dInstance.h>
#include <filament/data/assets/FilamentAsset3dTransform.h>

#include <vector>
#include <filament/Engine.h>
#include <filament/Scene.h>
#include <filament/MaterialInstance.h>
#include <filament/Texture.h>
#include <utils/Entity.h>

#include <glm/glm.hpp>

namespace lite {

// Filament-specific root instance (container for mesh instances)
// Uses hierarchy from Asset3dInstance - meshes are FilamentMeshAsset3dInstance children
class FilamentAsset3dInstance : public Asset3dInstance<FilamentAsset3dTransform> {
public:
    FilamentAsset3dInstance(
            EngineThread* ownerThread
        ,   utils::Entity entity
        ,   FilamentAsset3dTransform transform)
        :   Asset3dInstance(ownerThread, std::make_unique<FilamentAsset3dTransform>(transform))
        ,   m_entity(entity){

    };

    // Raiz criada pelo create: registra com o id pré-alocado [D51, DV-06].
    FilamentAsset3dInstance(
            EngineThread* ownerThread
        ,   int id
        ,   utils::Entity entity
        ,   FilamentAsset3dTransform transform)
        :   Asset3dInstance(ownerThread, id, std::make_unique<FilamentAsset3dTransform>(transform))
        ,   m_entity(entity){

    };

    ~FilamentAsset3dInstance() override = default;

    void setVisible(bool visible) override;

    // [D15/D50] Cópia profunda, na dona (passo 6 do flush): este nó, com o
    // TransientTransform, e os descendentes, ligados pelo setParent (DV-15).
    std::unique_ptr<EngineThreadBounded> copy() const override;

    // [D37] Aplica na dona o pai (DV-31), o nome, o local e o visível da
    // cópia, comparando antes. Não aplica os filhos: cada nó alterado recebe o
    // próprio commit.
    void applyChanges(const EngineThreadBounded& src, const FlushAccess&) override;

    // Entity for this node (used for transform hierarchy)
    utils::Entity getEntity() const { return m_entity; }

    //TODO IA: Isso deveria estar em um serviço de Materiais
    // Shared material instances (ownership - destroyed by factory)
    std::vector<filament::MaterialInstance*> materialInstances;

    //TODO IA: Isso deveria estar em um serviço de Assets
    // Shared textures (referenced from cache, not owned)
    std::vector<filament::Texture*> textures;

protected:
    // Cópia: a entidade é só um número, nunca usada para chamar a Filament
    // (R19). Materiais e texturas não vão para a cópia.
    FilamentAsset3dInstance(const FilamentAsset3dInstance& original, CopyTag tag);

private:
    
    utils::Entity m_entity;
};

} // namespace lite
