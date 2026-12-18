#pragma once

#include <cstdint>

// CPU-side mirror of the experimental Shared Virtual SDF Octree (SVSO) GPU
// records in shaders/includes/octree/VirtualSdfOctree.glsl. Only the renderer
// uses these sizes; the shader owns the field layout.
//
// The shared cache is a direct-mapped hash table with one entry per slot
// (40 bytes). Each entry's `state` is 0 empty, 1 writing, 2 ready. The buffer
// is cleared by a GPU transfer fill before every frame-slot dispatch, so a
// published entry is immutable for the rest of that frame and stale entries
// from earlier frames are never observable.
struct VirtualSdfCacheEntryGpu {
    uint32_t key0 = 0;
    uint32_t key1 = 0;
    uint32_t key2 = 0;
    uint32_t key3 = 0;
    uint32_t key4 = 0;
    uint32_t key5 = 0;
    uint32_t state = 0;
    float lower = 0.0f;
    float upper = 0.0f;
    uint32_t flags = 0;
};

static_assert(sizeof(VirtualSdfCacheEntryGpu) == 40,
              "VirtualSdfCacheEntryGpu must match the 40-byte GLSL layout");

inline constexpr uint32_t kVirtualSdfCacheEntryBytes =
    static_cast<uint32_t>(sizeof(VirtualSdfCacheEntryGpu));
inline constexpr uint32_t kVirtualSdfStatsCount = 32;
// PushConstant::virtualFlags bits (mirror VirtualSdfOctree.glsl).
inline constexpr uint32_t kVirtualSdfFlagLocal = 1u;
inline constexpr uint32_t kVirtualSdfFlagShared = 2u;
inline constexpr uint32_t kVirtualSdfFlagStats = 4u;
inline constexpr uint32_t kVirtualSdfMaxDepthLimit = 6u;
inline constexpr uint32_t kVirtualSdfStackCap = 32u;
