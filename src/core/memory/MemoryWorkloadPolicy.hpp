#pragma once

#include "src/core/memory/MemoryPressureLevel.hpp"

// Derived operating policy for the current pressure level. Callers (octree
// refinement, streaming, background generation, caches) query this instead of
// re-deriving thresholds. The policy never discards authoritative data.
struct MemoryWorkloadPolicy {
    MemoryPressureLevel level = MemoryPressureLevel::Normal;
    // Detail scale for requested refinement/LOD work (1.0 full request).
    double detailScale = 1.0;
    // Background/pre-generation work scale (0 = stop background work).
    double backgroundScale = 1.0;
    bool allowSpeculative = true;
    bool allowBackgroundRefinement = true;
    bool allowNonEssentialStreaming = true;
    bool allowNewCaches = true;
    bool evictUnusedCaches = false;
    bool evictDistantDetail = false;
    bool rejectExpensiveNewAllocations = false;
};
