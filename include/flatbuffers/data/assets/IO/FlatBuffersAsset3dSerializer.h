#pragma once

#include <core/data/assets/IO/AssetSerializer.h>

#include <string>

namespace lite {

// Persistência de Asset3dData sobre FlatBuffers (schema asset3d.fbs).
//
// Um único serializer grava a árvore inteira a partir da raiz; as subclasses
// (hoje só MeshAsset3dData) são reconhecidas por dynamic_cast, como no
// FlatBuffersSceneSerializer.
//
// NENHUM tipo gerado pelo flatc aparece aqui: o schema, o asset3d_generated.h
// e o runtime da biblioteca ficam dentro do .cpp.
//
// O formato tem file_identifier "LA3D" e um schema_version dentro do arquivo.
class FlatBuffersAsset3dSerializer : public AssetSerializer<Asset3dData> {
public:
    // false em qualquer falha: data nulo ou falha de escrita (path inválido,
    // disco cheio).
    bool saveAsset3dData(Asset3dData* data, std::string path) override;

    // TODO: load ainda não implementado — devolve sempre nullptr.
    Asset3dData* loadAsset3dData(std::string path) override;
};

} // namespace lite
