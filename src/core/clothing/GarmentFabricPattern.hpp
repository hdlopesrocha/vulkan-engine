#pragma once

#include <cstdint>

// Procedural textile pattern families evaluated by GarmentTextilePatternEvaluator
// and mirrored in shaders/includes/clothing/GarmentFabric.glsl.
enum class GarmentFabricPattern : uint32_t {
    PlainWeave = 0,
    TwillWeave,
    KnitStitch,
    RibKnit,
    SyntheticWeave,
    LeatherGrain,
    FibreIrregularity,
    Count
};

const char* garmentFabricPatternKey(GarmentFabricPattern pattern);
const char* garmentFabricPatternDisplayName(GarmentFabricPattern pattern);
bool garmentFabricPatternFromKey(const char* key, GarmentFabricPattern& out);
