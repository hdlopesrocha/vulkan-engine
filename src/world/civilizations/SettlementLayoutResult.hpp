#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/civilizations/BuildingMultiRootStampResult.hpp"
#include "src/world/civilizations/BuildingRootGroup.hpp"
#include "src/world/civilizations/BuildingSite.hpp"
#include "src/world/civilizations/SettlementArea.hpp"
#include "src/world/civilizations/SettlementBlock.hpp"
#include "src/world/civilizations/SettlementLayoutConfig.hpp"
#include "src/world/civilizations/SettlementLayoutDiagnostic.hpp"
#include "src/world/civilizations/SettlementPlot.hpp"
#include "src/world/civilizations/SettlementStreetFront.hpp"

// Complete Vulkan-free settlement planning output. The planner produces A2
// root groups and preflights them without owning or mutating any Octree; the
// caller binds actual targets and calls BuildingMultiRootStamper only when
// `success && rootPreflightSucceeded`. `contentHash()` is the deterministic
// serialized digest of the complete plan (geometry, ids, seeds, generation
// summaries, placements, root groups and diagnostics).
struct SettlementLayoutResult {
    bool success = false;
    bool rootPreflightSucceeded = false;
    std::string areaId;
    SettlementArea area;
    SettlementLayoutConfig config;
    std::vector<SettlementStreetFront> streetFronts;
    std::vector<SettlementBlock> blocks;
    std::vector<SettlementPlot> plots;
    std::vector<BuildingSite> sites;
    std::vector<BuildingRootGroup> rootGroups;
    BuildingMultiRootStampResult rootPreflight;
    std::vector<SettlementLayoutDiagnostic> diagnostics;

    std::size_t plotCount = 0;
    std::size_t siteCount = 0;
    std::size_t acceptedSiteCount = 0;
    std::size_t rejectedSiteCount = 0;
    std::size_t buildingCount = 0;
    double unallocatedFrontageMeters = 0.0;
    double unallocatedBlockAreaSquareMeters = 0.0;

    geojson::Value toJson() const;
    uint64_t contentHash() const;
};
