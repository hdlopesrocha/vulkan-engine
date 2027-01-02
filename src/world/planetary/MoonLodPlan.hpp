#pragma once

#include <glm/glm.hpp>

#include "src/world/planetary/MoonLodTier.hpp"

// Result of one lunar LOD policy evaluation. `regionCenter`/`regionRadius`
// describe the Moon-local refinement sphere for non-global tiers (ignored for
// Global, which always keeps the whole-Moon coarse representation).
struct MoonLodPlan {
    MoonLodTier tier = MoonLodTier::Global;
    float targetCellSizeMeters = 131072.0f;
    glm::vec3 regionCenter{0.0f};
    float regionRadiusMeters = 0.0f;
    double altitudeMeters = 0.0;
    double projectedErrorPixels = 0.0;
    double focalLengthPixels = 0.0;
    bool refine = false;
};
