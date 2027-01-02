#pragma once

#include <cstdint>

#include "src/world/planetary/MoonLodTier.hpp"

// Result of one lunar octree refinement pass. `refined` is false when the
// policy selected the existing global tier or the cached refinement region
// already covers the camera's requested tier.
struct MoonRefinementStats {
    MoonLodTier tier = MoonLodTier::Global;
    bool refined = false;
    float targetCellSizeMeters = 0.0f;
    float regionRadiusMeters = 0.0f;
    double projectedErrorPixels = 0.0;
    std::uint64_t nodesBefore = 0;
    std::uint64_t nodesAfter = 0;
    std::uint64_t structureGenerationBefore = 0;
    std::uint64_t structureGenerationAfter = 0;
    std::uint64_t reservedBytesAfter = 0;
};
