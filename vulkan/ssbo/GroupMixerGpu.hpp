#pragma once

#include <glm/glm.hpp>

// GPU mirror of materials/GroupMixerSettings. One record is used by both mixing
// levels. Plain std430 layout (every member is a 16-byte vector), matching
// shaders/includes/solid/MaterialMixCore.glsl.
struct alignas(16) GroupMixerGpu {
    glm::vec4 noise;   // x = noise layer, y = scale, z = offsetX, w = offsetY
    glm::vec4 blend;   // x = intensity, y = contrast, z = width, w = octaves
    glm::vec4 height;  // x = influence, y = min, z = max, w = persistence
    glm::uvec4 flags;  // x = enabled (1 = evaluate), y..w reserved
};
static_assert(sizeof(GroupMixerGpu) == 64, "GroupMixerGpu must be 64 bytes");
