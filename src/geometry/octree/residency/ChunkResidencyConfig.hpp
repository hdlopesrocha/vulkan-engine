#pragma once

#include <cstdint>
#include <memory>

#include "src/geometry/octree/residency/ChunkPagerConfig.hpp"

class ChunkStore;

// Explicit opt-in configuration for ChunkResidencyManager. No LocalScene owns
// a manager unless the caller installs one with a store and this config.
struct ChunkResidencyConfig {
    bool enabled = true;
    // Stable sidecar store identity/location supplied by the caller. Without
    // this the residency manager remains disabled.
    std::shared_ptr<ChunkStore> store;
    bool registerRegionsWithMemoryController = true;
    bool enablePressurePolicy = true;
    // Normal-pressure distance policy (0 disables distance-only page-out).
    float pageOutDistance = 0.0f;
    std::uint32_t maxChunksSavedPerMaintenance = 8;
    std::uint32_t maxChunksPagedOutPerMaintenance = 4;
    // Use the existing Streaming subsystem for transient pager scratch.
    ChunkPagerConfig pager;
};
