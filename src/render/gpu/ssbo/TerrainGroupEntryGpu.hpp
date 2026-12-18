#pragma once

#include <cstdint>

// GPU mirror of src/geometry/materials/TerrainGroupEntry (16 bytes, std430-safe).
struct alignas(16) TerrainGroupEntryGpu {
    uint32_t group = 0;
    uint32_t primaryMaterial = 0;
    float weight = 1.0f;
    uint32_t flags = 0;
};
static_assert(sizeof(TerrainGroupEntryGpu) == 16,
              "TerrainGroupEntryGpu must be 16 bytes");
