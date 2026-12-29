#pragma once

#include "src/world/botanical/BotanicalBranchHierarchy.hpp"
#include "src/world/botanical/BotanicalBranchLod.hpp"
#include "src/world/botanical/BotanicalWindDeformation.hpp"
#include "src/world/botanical/BotanicalWindProfile.hpp"
#include "src/world/botanical/BotanicalWindSample.hpp"

// Hierarchical branch/leaf wind deformation solver. Child branches inherit
// parent displacement and add local stiffness/drag/length/radius-dependent
// bend; foliage attachment nodes add coherent flutter. Pure function of
// hierarchy/profile/sample/time with deterministic stable phases.
class BotanicalWindSolver {
public:
    static BotanicalWindDeformation evaluate(
        const BotanicalBranchHierarchy& hierarchy,
        const BotanicalWindProfile& profile,
        const BotanicalWindSample& wind, float time,
        BotanicalBranchLod lod = BotanicalBranchLod::Close);
};
