#pragma once

#include <glm/glm.hpp>

#include "src/render/gpu/ssbo/GroupMixerGpu.hpp"
#include "src/render/gpu/ssbo/TerrainGroupEntryGpu.hpp"

// GPU mirror of src/geometry/materials/TerrainGroupMixer: independent level-2 noise plus up
// to four participating Material Groups (each keeping its own level-1 mixer).
struct alignas(16) TerrainMixerGpu {
    GroupMixerGpu mixer;                       // 64 bytes, level 2 settings
    TerrainGroupEntryGpu groups[4];            // 64 bytes
    glm::uvec4 counts;                         // x = group count
};
static_assert(sizeof(TerrainMixerGpu) == 176, "TerrainMixerGpu must be 176 bytes");
