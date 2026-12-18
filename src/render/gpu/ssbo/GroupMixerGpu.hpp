#pragma once

#include <glm/glm.hpp>

// GPU mirror of src/geometry/materials/GroupMixerSettings. One record is used by both mixing
// levels. Plain std430 layout (every member is a 16-byte vector), matching
// shaders/includes/solid/MaterialMixCore.glsl.
struct alignas(16) GroupMixerGpu {
    glm::vec4 noise;    // x = layer, y = scale, z = offsetX, w = offsetY
    glm::vec4 blend;    // x = intensity, y = contrast, z = width, w = octaves
    glm::vec4 height;   // x = influence, y = min, z = max, w = persistence
    glm::uvec4 flags;   // x = enabled, y = noiseType, z = blendMode, w reserved
    glm::vec4 voronoi;  // x = cellScale, y = jitter, z = border, w = metric
    glm::vec4 region;   // x = center, y = width, z = bumpInfluence, w reserved
};
static_assert(sizeof(GroupMixerGpu) == 96, "GroupMixerGpu must be 96 bytes");
