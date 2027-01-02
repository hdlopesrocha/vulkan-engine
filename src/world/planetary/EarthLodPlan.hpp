#pragma once

#include <glm/glm.hpp>

#include "src/world/planetary/EarthLodTier.hpp"

// Result of one Earth LOD policy evaluation. `regionCenter`/`regionRadius`
// describe the Earth-fixed refinement sphere for non-global tiers (ignored for
// Global, where the Level-A global representation covers the complete planet).
struct EarthLodPlan {
    EarthLodTier tier = EarthLodTier::Global;
    float targetCellSizeMeters = 32768.0f;
    glm::vec3 regionCenter{0.0f};
    float regionRadiusMeters = 0.0f;
    double altitudeMeters = 0.0;
    double projectedErrorPixels = 0.0;
    double focalLengthPixels = 0.0;
    bool refine = false;
};
