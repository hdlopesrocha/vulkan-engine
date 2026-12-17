#pragma once

#include <cstdint>

// One editable graph-node parameter exposed by a per-texture definition and
// the studio node editor. Values and bounds are authoring metadata only.
struct ProceduralTextureStudioParameter {
    uint32_t nodeIndex = 0u;
    uint32_t bank = 0u;     // 0 = paramsA, 1 = paramsB
    uint32_t component = 0u;  // 0..3 = x/y/z/w
    const char* label = "";
    float value = 0.0f;
    float minValue = -8.0f;
    float maxValue = 8.0f;
    uint32_t scaleLevel = 1u;
    uint32_t material = 0u;
};
