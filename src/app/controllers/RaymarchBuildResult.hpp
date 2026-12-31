#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "src/geometry/octree/raymarch/OctreeRaymarchTable.hpp"
#include "src/geometry/octree/raymarch/RaymarchBuildMode.hpp"
#include "src/geometry/octree/raymarch/RaymarchDirtyRegion.hpp"
#include "src/app/controllers/VegetationSampler.hpp"

namespace app {

// Stage-1 result of an asynchronous raymarch-table build: the built table plus
// an immutable sample snapshot the stage-2 grass worker can read while the
// render thread publishes the table.
struct RaymarchBuildResult {
    bool ok = false;
    uint64_t generation = 0;
    // Phase 5: CPU scene content epoch captured before traversal and the
    // identity of the source Scene; publication requires both to still match.
    uint64_t contentEpoch = 0;
    const void* sceneIdentity = nullptr;
    double buildMs = 0.0;
    RaymarchBuildMode mode = RaymarchBuildMode::Full;
    size_t dirtyBuckets = 0;
    std::shared_ptr<const OctreeRaymarchTable> sampleTable;
    std::shared_ptr<const std::vector<VegetationBucket>> previousSamples;
    RaymarchDirtyRegion dirty;
    bool scoped = false;
};

} // namespace app
