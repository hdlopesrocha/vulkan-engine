#pragma once

#include <vector>

#include "src/world/civilizations/BuildingMultiRootStampResult.hpp"
#include "src/world/civilizations/BuildingRootGroup.hpp"
#include "src/world/civilizations/BuildingRootTarget.hpp"

// Multi-root placement contract. Caller owns every Octree; each root group is
// independently preflighted (all groups before any mutation), configured and
// reset once per rebuild, and stamped without touching any other group's
// octree. No residency manager, paging or streaming is introduced here.
class BuildingMultiRootStamper {
public:
    static BuildingMultiRootStampResult preflight(
        const std::vector<BuildingRootGroup>& groups);

    static BuildingMultiRootStampResult stamp(
        const std::vector<BuildingRootGroup>& groups,
        const std::vector<BuildingRootTarget>& targets);
};
