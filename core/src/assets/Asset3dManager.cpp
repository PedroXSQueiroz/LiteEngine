#include <core/assets/assetManager/Asset3dDataManager.h>
#include <filesystem> // C++17
#include <ranges>
namespace fs = std::filesystem;

using namespace lite;


std::unique_ptr<EngineThreadBounded> AssetStorageData::copy() const
{
    return std::make_unique<AssetStorageData>(
        this->assetName,
        this->assetTypeName,
        this->assetPath,
        this->originalPath,
        nullptr
    );
}

void AssetStorageData::applyChanges(const EngineThreadBounded& src, const FlushAccess&) 
{
    const AssetStorageData& original = static_cast<const AssetStorageData&>(src);
    this->assetName     = original.assetName;
    this->assetPath     = original.assetPath;
    this->assetTypeName = original.assetTypeName;
    this->originalPath  = original.originalPath;
}

void Asset3dDataManager::loadSet(std::string setPath){

}

bool Asset3dDataManager::import(std::string path){

    //identificar se é fbx, gltf, obj

    fs::path assetFile              = path;
    std::string assetFileExtension  = assetFile.extension().string();
    std::string assetFileName       = assetFile.filename().string(); 
    fs::path assetFolder            = assetFile.parent_path();


    if(!this->extensionToImporter.contains(assetFileExtension))
    {
        return false;
    }

    Asset3dData root;
    std::vector<std::unique_ptr<MaterialData>> materials;
    this->extensionToImporter[assetFileExtension]->import(assetFile.string(), root, materials);

    if(!this->assetTypeToAssetSerializer.contains("3d")) 
    {
        return false;
    }
    std::string innerAssetPath = assetFolder.append(assetFileName).string();

    if( this->assetTypeToAssetSerializer["3d"]->saveAsset3d(root, innerAssetPath) ) 
    {
        assetSet.emplace(
            assetFileName,
            new AssetStorageData(
                assetFileName,
                "3d",
                innerAssetPath,
                path,
                this
            )
        );
        
        for(std::unique_ptr<MaterialData>& material : materials)
        {
            std::string materialName = std::format("%s_m_%s", assetFileName, material->name);
            std::string innerMaterialAssetPath = assetFolder.append(materialName).string();
            
            MaterialData currentMaterialRef = *material.get();

            if(this->materialTypeToMaterialSerializer.contains(material->type) 
            && this->materialTypeToMaterialSerializer[material->type]->saveMaterial(&currentMaterialRef, innerMaterialAssetPath))
            {
                assetSet.emplace(
                    materialName,
                    new AssetStorageData(
                        materialName,
                        "material",
                        innerMaterialAssetPath,
                        path,
                        this
                    )
                );
            }
    
        }
    }



    return true;
}

void Asset3dDataManager::add(Asset3dData* data){

}

Asset3dData* Asset3dDataManager::get(std::string name){
    if(data3dCache.contains(name))
    {
        return data3dCache[name];
    }

    if(assetSet.contains(name))
    {
        AssetStorageData* storage = assetSet[name];
    }

    return nullptr;
}

void Asset3dDataManager::registerImporter(std::string extension, Asset3dImporter* importer) {
    this->extensionToImporter.emplace(extension, importer);
}

void Asset3dDataManager::registerTypeMapper(std::string assetTypeName, Asset3dDTOMapper* mapper) {
    this->assetTypeMappers.emplace(assetTypeName, mapper);
}

std::vector<AssetStorageData*> Asset3dDataManager::list()
{
    auto assetIterator = std::views::values(this->assetSet);
    return std::vector<AssetStorageData*> { assetIterator.begin(), assetIterator.end() };
}

bool Asset3dDataManager::setup()
{
    return true;
}

void Asset3dDataManager::cleanup()
{
}

void Asset3dDataManager::update(float dt)
{
}

void Asset3dDataManager::finalizeDeletion(const std::vector<int>& ids)
{
}