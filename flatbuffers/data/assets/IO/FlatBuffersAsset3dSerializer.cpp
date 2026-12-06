#include <flatbuffers/data/assets/IO/FlatBuffersAsset3dSerializer.h>

#include <core/data/assets/MeshAsset3dData.h>

#include <flatbuffers/data/assets/IO/asset3d_generated.h>

#include <glm/gtc/type_ptr.hpp>

#include <fstream>
#include <vector>
#include <cstdint>

namespace lite {

namespace {

namespace fbs = lite::serialization::asset3d;

// Geração de formato que esta build grava.
constexpr uint32_t SCHEMA_VERSION = 1;

// --------------------------------------------------------------------------
// Conversões de tipo de valor (glm -> structs do schema)
// --------------------------------------------------------------------------

fbs::Vec2 toFb(const glm::vec2& v) { return fbs::Vec2(v.x, v.y); }
fbs::Vec3 toFb(const glm::vec3& v) { return fbs::Vec3(v.x, v.y, v.z); }

fbs::Mat4 toFb(const glm::mat4& m) {
    // glm é column-major e o Mat4 do schema guarda os 16 floats na mesma ordem.
    return fbs::Mat4(::flatbuffers::span<const float, 16>(glm::value_ptr(m), 16));
}

// --------------------------------------------------------------------------
// SAVE: Asset3dData -> FlatBuffers
// --------------------------------------------------------------------------

// Devolve o offset da table concreta e escreve em outType qual variante da
// union NodeKind foi construída. Recursiva: os filhos são construídos antes do
// pai (o FlatBuffers não permite abrir uma table dentro de outra).
::flatbuffers::Offset<void> buildNode(
    ::flatbuffers::FlatBufferBuilder& fbb,
    Asset3dData& node,
    fbs::NodeKind& outType
) {
    std::vector<uint8_t> childrenTypes;
    std::vector<::flatbuffers::Offset<void>> children;
    childrenTypes.reserve(node.children.size());
    children.reserve(node.children.size());

    for (const auto& child : node.children) {
        if (!child) continue;
        fbs::NodeKind childType = fbs::NodeKind_NONE;
        auto childOffset = buildNode(fbb, *child, childType);
        childrenTypes.push_back(static_cast<uint8_t>(childType));
        children.push_back(childOffset);
    }

    const fbs::Mat4 localTransform = toFb(node.localTransform);
    const std::string type = node.assetTypeName();

    auto base = fbs::CreateNodeFBDirect(
        fbb,
        type.c_str(),
        node.name.c_str(),
        &localTransform,
        &childrenTypes,
        &children
    );

    if (const auto* mesh = dynamic_cast<const MeshAsset3dData*>(&node)) {
        std::vector<fbs::Vec3> positions;
        positions.reserve(mesh->positions.size());
        for (const glm::vec3& p : mesh->positions) positions.push_back(toFb(p));

        std::vector<fbs::Vec3> normals;
        normals.reserve(mesh->normals.size());
        for (const glm::vec3& n : mesh->normals) normals.push_back(toFb(n));

        std::vector<fbs::Vec2> uvs;
        uvs.reserve(mesh->uvs.size());
        for (const glm::vec2& uv : mesh->uvs) uvs.push_back(toFb(uv));

        const fbs::Vec3 boundsMin = toFb(mesh->boundsMin);
        const fbs::Vec3 boundsMax = toFb(mesh->boundsMax);

        outType = fbs::NodeKind_MeshNodeFB;
        return fbs::CreateMeshNodeFBDirect(
            fbb,
            base,
            &positions,
            &normals,
            &uvs,
            &mesh->indices,
            &boundsMin,
            &boundsMax,
            mesh->materialName.c_str()
        ).Union();
    }

    outType = fbs::NodeKind_NodeFB;
    return base.Union();
}

} // namespace

bool FlatBuffersAsset3dSerializer::saveAsset3dData(Asset3dData* data, std::string path) {
    if (!data) return false;

    ::flatbuffers::FlatBufferBuilder fbb;

    fbs::NodeKind rootType = fbs::NodeKind_NONE;
    auto rootNode = buildNode(fbb, *data, rootType);

    auto root = fbs::CreateAsset3dFileFB(fbb, SCHEMA_VERSION, rootType, rootNode);

    // Carimba o file_identifier "LA3D" junto com a raiz.
    fbs::FinishAsset3dFileFBBuffer(fbb, root);

    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) return false;

    file.write(reinterpret_cast<const char*>(fbb.GetBufferPointer()),
               static_cast<std::streamsize>(fbb.GetSize()));

    return file.good();
}

Asset3dData* FlatBuffersAsset3dSerializer::loadAsset3dData(std::string path) {
    // TODO: implementar o load.
    return nullptr;
}

} // namespace lite
