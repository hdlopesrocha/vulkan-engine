#pragma once

#include <cstdint>

// GPU mirror of src/geometry/materials/MaterialMixReference: one 16-byte record per brush.
// The octree still stores one int per vertex; this table resolves it to the
// direct layer, a group mixer or a terrain mixer without touching geometry.
struct alignas(16) MaterialMixRefGpu {
    uint32_t mode = 0;   // MaterialMixMode: 0 direct, 1 group, 2 terrain mix
    uint32_t index = 0;  // group id or terrain mixer id
    uint32_t primary = 0;  // authoritative material index (params / pin)
    uint32_t flags = 0;
};
static_assert(sizeof(MaterialMixRefGpu) == 16, "MaterialMixRefGpu must be 16 bytes");
