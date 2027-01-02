#pragma once

#include <glm/glm.hpp>

#include "src/world/planetary/EarthLodTier.hpp"
#include "src/world/planetary/EarthRefinementPriority.hpp"

// One prioritized Earth-local octree refinement region produced by
// EarthRefinementPlanner and applied by EarthTerrainOctree.
struct EarthRefinementRegion {
    EarthRefinementPriority priority = EarthRefinementPriority::CurrentVicinity;
    EarthLodTier tier = EarthLodTier::Global;
    glm::vec3 direction{0.0f, 0.0f, 1.0f};
    glm::vec3 centerPlanetFixed{6371000.0f, 0.0f, 0.0f};
    float regionRadiusMeters = 0.0f;
    float targetCellSizeMeters = 0.0f;
    double altitudeMeters = 0.0;
    double projectedErrorPixels = 0.0;
    double score = 0.0;
};
