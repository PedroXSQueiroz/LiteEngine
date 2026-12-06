#pragma once

#include <core/concepts/EngineConcepts.h>

#include <string>

namespace lite{

    class Asset3DSerializerBase {

        public:

        virtual bool saveAsset3d(Asset3dData& data, std::string path) = 0;

        virtual Asset3dData* loadAsset3d(std::string path) = 0;

        
    };
    
    class MaterialSerializerBase {
        
        public:
        
        virtual bool saveMaterial(MaterialData* material, std::string path) = 0;

        virtual MaterialData* loadMaterial(std::string path) = 0;

    };
    
    template<Asset3dDataConcept AD>
    class AssetSerializer : public Asset3DSerializerBase{
    
        public:

        virtual bool saveAsset3d(Asset3dData& data, std::string path) override {
            return saveAsset3dData( static_cast<AD*> (&data), path );
        }

        virtual Asset3dData* loadAsset3d(std::string path) override {
            return static_cast<Asset3dData*>(loadAsset3dData(path));
        }

        virtual bool saveAsset3dData(AD* data, std::string path) = 0;

        virtual AD* loadAsset3dData(std::string path) = 0;

    };

    template<MaterialDataConcept MD>
    class MaterialSerializer : public MaterialSerializerBase 
    {
        public:

        virtual bool saveMaterial(MaterialData* data, std::string path) override {
            return saveMaterialData( static_cast<MD*> (data), path );
        }

        virtual MaterialData* loadMaterial(std::string path) override {
            return static_cast<MaterialData*>(loadMaterialData(path));
        }

        virtual bool saveMaterialData(MD* material, std::string path) = 0;

        virtual MD* loadMaterialData(std::string path) = 0;

    };



}