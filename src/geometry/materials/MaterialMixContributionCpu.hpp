#pragma once

#include <cstdint>

// One resolved material contribution (CPU twin of MixContribution in
// shaders/includes/solid/MaterialMixCore.glsl).
struct MaterialMixContributionCpu {
    uint32_t material = 0;
    int32_t group = -1;
    float weight = 0.0f;
    float scale = 1.0f;
};
