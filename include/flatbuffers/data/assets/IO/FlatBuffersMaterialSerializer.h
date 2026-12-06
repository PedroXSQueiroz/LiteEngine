#pragma once

#include <core/data/assets/IO/AssetSerializer.h>

#include <string>

namespace lite {

// Persistência de MPBRLitMaterialData sobre FlatBuffers (schema material.fbs).
//
// NENHUM tipo gerado pelo flatc aparece aqui: o schema, o material_generated.h
// e o runtime da biblioteca ficam dentro do .cpp.
//
// O formato tem file_identifier "LMAT" e um schema_version dentro do arquivo.
class FlatBuffersMaterialSerializer : public MaterialSerializer<MPBRLitMaterialData> {
public:
    // false em qualquer falha: material nulo ou falha de escrita (path
    // inválido, disco cheio).
    bool saveMaterialData(MPBRLitMaterialData* material, std::string path) override;

    // TODO: load ainda não implementado — devolve sempre nullptr.
    MPBRLitMaterialData* loadMaterialData(std::string path) override;
};

} // namespace lite
