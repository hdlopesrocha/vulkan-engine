#pragma once

#include <cstdint>

// Initial deterministic soil classification. Like GeologicalClass, this is
// semantic data independent of material/brush indices.
enum class SoilClass : std::uint8_t {
    Bedrock = 0,
    ThinSoil = 1,
    Sandy = 2,
    Gravelly = 3,
    Alluvial = 4,
    Loam = 5,
    Count = 6
};

const char* soilClassName(SoilClass value);
const char* soilMaterialKey(SoilClass value);
