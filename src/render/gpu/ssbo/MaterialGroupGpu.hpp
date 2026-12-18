#pragma once

#include <glm/glm.hpp>

#include "src/render/gpu/ssbo/GroupMixerGpu.hpp"
#include "src/render/gpu/ssbo/MaterialVariationGpu.hpp"

// GPU mirror of src/geometry/materials/MaterialGroup. Fixed four-variation budget keeps the
// record at 192 bytes and the shader loop bounded; the CPU validation reports
// authored variations that exceed it.
struct alignas(16) MaterialGroupGpu {
    GroupMixerGpu mixer;                       // 64 bytes, level 1 settings
    MaterialVariationGpu variations[4];        // 64 bytes
    glm::uvec4 counts;                         // x = variation count
    glm::vec4 params;                          // x = variationInfluence,
                                               // y = textureScale, z/w reserved
    glm::vec4 vegetation;                      // x grass, y bush, z ground, w tree
    glm::vec4 vegetationTint;                  // rgb tint, w canopy coverage
};
static_assert(sizeof(MaterialGroupGpu) == 224, "MaterialGroupGpu must be 224 bytes");
