#pragma once

#include <cstdint>

#include "src/world/planetary/EarthLodTier.hpp"
#include "src/world/planetary/EarthRefinementPriority.hpp"

// Result of one Earth octree refinement pass. `refined` is false when the
// policy selected the Level-A global tier only or the cached regions already
// cover the requested work.
struct EarthRefinementStats {
    EarthLodTier tier = EarthLodTier::Global;
    bool refined = false;
    float targetCellSizeMeters = 0.0f;
    float regionRadiusMeters = 0.0f;
    double projectedErrorPixels = 0.0;
    int regionsRequested = 0;
    int regionsRefined = 0;
    EarthRefinementPriority highestPriority = EarthRefinementPriority::CurrentVicinity;
    std::uint64_t nodesBefore = 0;
    std::uint64_t nodesAfter = 0;
    std::uint64_t surfaceNodesBefore = 0;
    std::uint64_t surfaceNodesAfter = 0;
    std::uint64_t structureGenerationBefore = 0;
    std::uint64_t structureGenerationAfter = 0;
    std::uint64_t reservedBytesAfter = 0;
};
