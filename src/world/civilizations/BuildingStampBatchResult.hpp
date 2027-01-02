#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/civilizations/BuildingDiagnostic.hpp"
#include "src/world/civilizations/BuildingRootCostEstimate.hpp"
#include "src/world/civilizations/BuildingStampItemResult.hpp"
#include "src/world/civilizations/BuildingWorldBounds.hpp"

// Result of preflight or execution of one ordered root batch. `targetMutated`
// becomes true only after the target octree was configured/reset; there is no
// rollback after preflight, and `stampedItemCount` reports how many items were
// actually applied if execution fails midway.
struct BuildingStampBatchResult {
    bool success = false;
    bool preflightSucceeded = false;
    bool targetMutated = false;
    bool preflightOnly = false;
    std::string rootId;
    std::string layerId;
    BuildingWorldBounds aggregateBounds;
    glm::vec3 rootMin{0.0f};
    float rootLength = 0.0f;
    BuildingRootCostEstimate costEstimate;
    std::size_t stampedItemCount = 0;
    std::vector<BuildingStampItemResult> items;
    std::vector<BuildingDiagnostic> diagnostics;

    bool succeeded() const { return success; }
};
