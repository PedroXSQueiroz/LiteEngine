#pragma once

#include <concepts>
#include <core/data/assets/Asset3dData.h>

namespace lite {

    template<typename A>
    concept Asset3dDataConcept = std::derived_from<A, Asset3dData>;

}