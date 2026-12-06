#include <flatbuffers/data/assets/IO/FlatBuffersMaterialSerializer.h>

#include <flatbuffers/data/assets/IO/material_generated.h>

#include <fstream>
#include <optional>
#include <cstdint>

namespace lite {

namespace {

namespace fbs = lite::serialization::material;

// Geração de formato que esta build grava.
constexpr uint32_t SCHEMA_VERSION = 1;

// --------------------------------------------------------------------------
// Conversões de tipo de valor (glm -> structs do schema)
// --------------------------------------------------------------------------

fbs::Vec3 toFb(const glm::vec3& v) { return fbs::Vec3(v.x, v.y, v.z); }
fbs::Vec4 toFb(const glm::vec4& v) { return fbs::Vec4(v.x, v.y, v.z, v.w); }

// --------------------------------------------------------------------------
// SAVE: MaterialData -> FlatBuffers
// --------------------------------------------------------------------------

::flatbuffers::Offset<fbs::TextureInfoFB> buildTexture(
    ::flatbuffers::FlatBufferBuilder& fbb,
    const std::optional<TextureInfo>& texture
) {
    if (!texture.has_value()) return 0;

    return fbs::CreateTextureInfoFBDirect(
        fbb,
        texture->path.c_str(),
        texture->embeddedData.empty() ? nullptr : &texture->embeddedData,
        texture->sRGB,
        texture->width,
        texture->height,
        texture->channels
    );
}

} // namespace

bool FlatBuffersMaterialSerializer::saveMaterialData(MPBRLitMaterialData* material, std::string path) {
    if (!material) return false;

    ::flatbuffers::FlatBufferBuilder fbb;

    // Tudo que é table aninhada nasce ANTES da table que a contém: o
    // FlatBuffers não permite abrir uma table dentro de outra.
    auto base = fbs::CreateMaterialFBDirect(fbb, material->type.c_str(), material->name.c_str());

    auto baseColorTexture         = buildTexture(fbb, material->baseColorTexture);
    auto normalTexture            = buildTexture(fbb, material->normalTexture);
    auto metallicRoughnessTexture = buildTexture(fbb, material->metallicRoughnessTexture);
    auto occlusionTexture         = buildTexture(fbb, material->occlusionTexture);
    auto emissiveTexture          = buildTexture(fbb, material->emissiveTexture);

    const fbs::Vec4 baseColorFactor = toFb(material->baseColorFactor);
    const fbs::Vec3 emissiveFactor  = toFb(material->emissiveFactor);

    auto pbr = fbs::CreateMPBRLitMaterialFB(
        fbb,
        base,
        &baseColorFactor,
        material->metallicFactor,
        material->roughnessFactor,
        &emissiveFactor,
        baseColorTexture,
        normalTexture,
        metallicRoughnessTexture,
        occlusionTexture,
        emissiveTexture
    );

    auto root = fbs::CreateMaterialFileFB(
        fbb,
        SCHEMA_VERSION,
        fbs::MaterialKind_MPBRLitMaterialFB,
        pbr.Union()
    );

    // Carimba o file_identifier "LMAT" junto com a raiz.
    fbs::FinishMaterialFileFBBuffer(fbb, root);

    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) return false;

    file.write(reinterpret_cast<const char*>(fbb.GetBufferPointer()),
               static_cast<std::streamsize>(fbb.GetSize()));

    return file.good();
}

MPBRLitMaterialData* FlatBuffersMaterialSerializer::loadMaterialData(std::string path) {
    // TODO: implementar o load.
    return nullptr;
}

} // namespace lite
