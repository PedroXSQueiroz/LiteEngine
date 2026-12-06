#pragma once

#include <concepts>
#include <core/data/assets/MaterialData.h>

namespace lite{

    template<typename M>
    concept MaterialDataConcept = std::derived_from<M, MaterialData>;

}