#pragma once

#include <string>
#include <vector>

#include "src/world/civilizations/BuildingMultiRootStampResult.hpp"
#include "src/world/civilizations/BuildingPlacement.hpp"
#include "src/world/civilizations/BuildingRootBudget.hpp"
#include "src/world/civilizations/BuildingRootGroup.hpp"
#include "src/world/civilizations/SettlementLayoutConfig.hpp"
#include "src/world/civilizations/SettlementLayoutDiagnostic.hpp"

// Deterministic spatial grouping of accepted building placements into
// reusable A2 BuildingRootGroups. Groups are built from actual placement world
// bounds centres on a configurable world-aligned cell grid; each placement is
// included exactly once, groups are ordered by cell coordinate, placements
// inside a group are ordered by stable siteId, and every group is preflighted
// through BuildingMultiRootStamper::preflight() before any Octree exists.
class SettlementRootPartitioner {
public:
    static bool partition(
        const std::vector<BuildingPlacement>& placements,
        const std::string& areaId,
        const SettlementLayoutConfig& config,
        const BuildingRootBudget& rootBudget,
        std::vector<BuildingRootGroup>& outGroups,
        std::vector<SettlementLayoutDiagnostic>& diagnostics,
        BuildingMultiRootStampResult* outPreflight = nullptr);
};
