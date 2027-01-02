#pragma once

#include <string>
#include <vector>

#include "src/world/civilizations/BuildingPlacement.hpp"
#include "src/world/civilizations/BuildingRootBudget.hpp"

// Ordered single-root placement batch. The owning world system supplies
// `rootId`/`layerId`; placements may carry matching target ids or leave them
// empty to inherit. Non-empty batches require both ids. Empty batches are
// valid no-ops that never configure/reset the target octree.
struct BuildingStampBatchRequest {
    std::string rootId;
    std::string layerId;
    std::vector<BuildingPlacement> placements;
    BuildingRootBudget budget;
};
