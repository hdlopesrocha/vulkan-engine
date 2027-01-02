#pragma once

#include <vector>

#include <glm/glm.hpp>

#include "src/world/planetary/EarthLodPlan.hpp"
#include "src/world/planetary/EarthLodSettings.hpp"
#include "src/world/planetary/EarthRefinementRegion.hpp"
#include "src/world/planetary/EarthTerrainSdf.hpp"

// Pure deterministic planner that orders Earth refinement regions by the
// required camera-driven priorities: current camera vicinity, predicted camera
// trajectory, visible regions needing detail, then nearby seam neighborhoods.
// The planner never mutates the octree or global representation; callers apply
// the returned bounded list through EarthTerrainOctree. Total refined area is
// bounded (maxRegions) and never approaches a whole-planet high-res build.
class EarthRefinementPlanner {
public:
    struct Request {
        glm::dvec3 cameraPlanetFixed{0.0};
        glm::dvec3 cameraLookDirectionPlanetFixed{0.0, 0.0, -1.0};
        std::vector<glm::dvec3> predictedCameraPlanetFixed;
        int maxRegions = 8;
        bool includeVisibleRegion = true;
        bool includeSeamNeighborhoods = true;
    };

    static EarthLodPlan evaluateCameraPlan(
        const glm::dvec3& cameraPlanetFixed,
        const EarthTerrainSdf& terrain,
        const EarthLodSettings& settings,
        bool hasPreviousTier = false,
        EarthLodTier previousTier = EarthLodTier::Global);

    static std::vector<EarthRefinementRegion> buildRegions(
        const Request& request,
        const EarthTerrainSdf& terrain,
        const EarthLodSettings& settings,
        bool hasPreviousTier = false,
        EarthLodTier previousTier = EarthLodTier::Global);

    static void sortByPriority(std::vector<EarthRefinementRegion>& regions);
    static const char* priorityName(EarthRefinementPriority priority);
};
