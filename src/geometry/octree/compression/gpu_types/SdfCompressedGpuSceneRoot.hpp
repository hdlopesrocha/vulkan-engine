#pragma once

#include <cstdint>

// Per-renderer-root compressed range in the combined scene GPU table.
// roots[0..rootCount) are stored immediately after the LOD records in the
// flat word buffer (16 bytes / 4 words each). `rootInstance` is the absolute
// template-instance index for a recursive structural root; flags bit0 means
// compressed data is present for this root, bit1 means structural root.
struct SdfCompressedGpuSceneRoot {
    uint32_t instanceBase = 0;
    uint32_t instanceCount = 0;
    uint32_t rootInstance = 0;
    uint32_t flags = 0;
};
static_assert(sizeof(SdfCompressedGpuSceneRoot) == 16,
              "SdfCompressedGpuSceneRoot must be 16 bytes");
