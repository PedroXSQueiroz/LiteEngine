#include <core/data/assets/IO/AssetSerializer.h>

#include <core/data/assets/MeshAsset3dData.h>

namespace lite {

    class FlatBufferAssetNodeSerializer : public AssetSerializer<Asset3dData>
    {

    };

    class FlatBufferAssetMeshSerializer : public AssetSerializer<MeshAsset3dData>
    {

    };

}