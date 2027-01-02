#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/civilizations/BuildingDiagnostic.hpp"
#include "src/world/civilizations/BuildingRootCostEstimate.hpp"
#include "src/world/civilizations/BuildingStampItemResult.hpp"
#include "src/world/civilizations/BuildingWorldBounds.hpp"

// Result/diagnostics for one root group. `rootId`, `layerId`, bounds, root
// configuration, ordered item results and diagnostics identify the affected
// root and building on failure. `targetMutated` records whether this root's
// octree was configured/reset during execution.
struct BuildingRootStampResult {
    std::string rootId;
    std::string layerId;
    bool success = false;
    bool preflightSucceeded = false;
    bool targetMutated = false;
    BuildingWorldBounds aggregateBounds;
    glm::vec3 rootMin{0.0f};
    float rootLength = 0.0f;
    BuildingRootCostEstimate costEstimate;
    std::size_t stampedItemCount = 0;
    std::vector<BuildingStampItemResult> items;
    std::vector<BuildingDiagnostic> diagnostics;
};
