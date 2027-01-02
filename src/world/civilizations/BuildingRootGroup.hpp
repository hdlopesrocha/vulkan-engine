#pragma once

#include <string>
#include <vector>

#include "src/world/civilizations/BuildingPlacement.hpp"
#include "src/world/civilizations/BuildingRootBudget.hpp"

// Ordered placements targeting one caller-owned world octree root. The owning
// world system chooses spatial grouping (not one root per building and not one
// unbounded city root); the caller owns the corresponding Octree lifetime via
// BuildingRootTarget.
struct BuildingRootGroup {
    std::string rootId;
    std::string layerId;
    std::vector<BuildingPlacement> placements;
    BuildingRootBudget budget;
};
