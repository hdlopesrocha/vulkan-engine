#pragma once

#include <glm/glm.hpp>

// std430 mirror of src/geometry/materials/TextureMixer.hpp. One shared record per explicit
// weighted mixer, indexed by MaterialMixReference::index when mode == TextureMix.
struct alignas(16) TextureMixerEntryGpu {
    uint32_t material = 0;
    float weight = 0.0f;
    uint32_t group = 0;      // owning Material Group (vegetation rules / tint)
    uint32_t flags = 0;
    glm::vec4 vegetation = glm::vec4(0.0f);  // grass, bush, ground, tree
    glm::vec4 tintCanopy = glm::vec4(1.0f, 1.0f, 1.0f, 0.0f);
};
static_assert(sizeof(TextureMixerEntryGpu) == 48,
              "TextureMixerEntryGpu must match the GLSL std430 twin (48 B)");

struct alignas(16) TextureMixerGpu {
    TextureMixerEntryGpu entries[4];
    glm::uvec4 counts = glm::uvec4(0u); // x = contribution count
};
static_assert(sizeof(TextureMixerGpu) == 208,
              "TextureMixerGpu must match the GLSL std430 twin (4 x 48 + 16 B)");
