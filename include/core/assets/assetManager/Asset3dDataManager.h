#pragma once

#include <core/threading/EngineThread.h>
#include <core/data/assets/Asset3dData.h>
#include <core/assets/importer/Asset3dImporter.h>
#include <core/data/assets/IO/Asset3dDTOMapper.h>
#include <core/data/assets/IO/AssetSerializer.h>

#include <set>
#include <map>

namespace lite {
    
    class AssetStorageData : public EngineThreadBounded{
        
        public: 
        
        AssetStorageData(
            std::string assetName,
            std::string assetTypeName,
            std::string assetPath,
            std::string originalPath,
            EngineThread* threadOwner 
        ):  EngineThreadBounded(threadOwner),
            assetName(assetName)
        ,   assetTypeName(assetTypeName)
        ,   originalPath(originalPath)
        ,   assetPath(assetPath) 
        {};
        
        std::string getAssetName()
        {
            return this->assetName;
        };

        std::string getAssetType()
        {
            return this->assetTypeName;
        };

        std::string getAssetPath()
        {
            return this->assetPath;
        };

        virtual std::unique_ptr<EngineThreadBounded> copy() const override;                       
        virtual void applyChanges(const EngineThreadBounded& src, const FlushAccess&) override;

        bool operator =(AssetStorageData otherData)
        {
            return otherData.assetName == this->assetName;
        }

        bool operator <(AssetStorageData otherData)
        {
            return otherData.assetName < this->assetName;
        }

        private:
        
        std::string assetName;
        
        std::string assetTypeName;

        std::string originalPath; 

        std::string assetPath;

    };
    
    
    
    class Asset3dDataManager : public ManagedEngineThread{
        
        public:

        Asset3dDataManager(std::string assetsRoot)
        :ManagedEngineThread("dataManager"),
        rootAssetsPath(assetsRoot){};
    
        void loadSet(std::string setPath);

        bool import(std::string path);

        void add(Asset3dData* data);

        Asset3dData* get(std::string name);

        void registerImporter(std::string extension, Asset3dImporter* importer);

        void registerTypeMapper(std::string assetTypeName, Asset3dDTOMapper* mapper);

        std::vector<AssetStorageData*> list();

        protected:

        bool setup() override;

        void cleanup() override;

        void update(float dt) override;

        void finalizeDeletion(const std::vector<int>& ids) override;

        private:

        std::string rootAssetsPath;

        std::map<std::string, AssetStorageData*> assetSet;

        std::map<std::string, Asset3dData*> data3dCache;

        std::map<std::string, MaterialData*> materialDataCache;
        
        std::map<std::string, Asset3dImporter*> extensionToImporter;

        std::map<std::string, Asset3DSerializerBase*> assetTypeToAssetSerializer;

        std::map<std::string, MaterialSerializerBase*> materialTypeToMaterialSerializer;

        std::map<std::string, Asset3dDTOMapper*> assetTypeMappers;
    };

}