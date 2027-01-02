#pragma once

#include "src/world/civilizations/BuildingTypologyRegistry.hpp"
#include "src/world/civilizations/BuildingTypologyResolver.hpp"
#include "src/world/civilizations/SettlementLayoutRequest.hpp"
#include "src/world/civilizations/SettlementLayoutResult.hpp"
#include "src/world/history/HistoricalDatabase.hpp"

// Vulkan-free settlement site, plot and street-front planner. Consumes the
// existing EnvironmentalField and resolved LinearFeatureNetwork read-only,
// extracts road frontages through LinearFeatureNetwork APIs, subdivides
// deterministic buildable plots, resolves explicit A1 BuildingRequests through
// BuildingTypologyResolver, converts successes to A2 BuildingPlacements and
// produces spatially grouped, preflighted A2 BuildingRootGroups without owning
// or mutating any Octree.
class SettlementLayoutPlanner {
public:
    static SettlementLayoutResult plan(
        const SettlementLayoutRequest& request, const HistoricalDatabase& db,
        const BuildingTypologyRegistry& registry,
        const BuildingTypologyResolver& resolver);
};
