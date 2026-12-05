#include <core/concepts/EngineConcepts.h>

namespace lite{
    
    template<Asset3dDataConcept AssetData>
    class AssetSerializer{
    
        virtual bool save(AssetData data, std::string path);
    
        virtual AssetData load(std::string path);
    
    };

}