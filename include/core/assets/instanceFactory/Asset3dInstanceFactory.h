#pragma once

#include <memory>
#include <vector>

#include <core/concepts/Asset3dConcept.h>
#include <core/concepts/TransformConcept.h>
#include <core/data/assets/Asset3dData.h>
#include <core/data/assets/MaterialData.h>

namespace lite {

// Abstract interface for instantiating 3D assets to GPU
// Implementations: FilamentInstanceFactory, etc.
template<Asset3dConcept Asset, TransformConcept Transform>
class Asset3dInstanceFactory {
public:
    
using AssetType = Asset;
using TransformType = Transform;

    virtual ~Asset3dInstanceFactory() = default;

    // Create GPU resources from node tree and materials
    // ownerThread: thread dona dos nós criados (raiz e filhos), passada pela
    // Scene [D62/DV-13].
    // rootId: id pré-alocado pelo create; a raiz se registra com ele [D51, DV-06].
    virtual std::unique_ptr<Asset> instantiateAsset(
        const Asset3dData& rootNode,
        Transform transform,
        const std::vector<std::unique_ptr<MaterialData>>& materials,
        EngineThread* ownerThread,
        int rootId
    ) = 0;

    // Libera, na hora, os recursos de GPU da raiz e da subárvore. Não marca
    // nada: quem marca é o flush (D23). Chamado pela Scene, no finalizeDeletion
    // do flush seguinte à marcação (D25, D69).
    virtual bool destroyAsset(Asset* instance) = 0;
};

} // namespace lite
