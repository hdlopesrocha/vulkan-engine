#pragma once

#include <array>

#include "../FoliageParameters.hpp"
#include "../TreeGrowthParameters.hpp"
#include "BranchingProfile.hpp"
#include "CrownProfile.hpp"
#include "ThicknessProfile.hpp"
#include "TreeAgeProfile.hpp"
#include "TreeAgeStage.hpp"
#include "TreeSpeciesId.hpp"
#include "TrunkProfile.hpp"
#include "VariationProfile.hpp"

namespace tree {

// Immutable data-driven species description. A profile is copied into a
// per-instance TreeParameters snapshot by the presets/applicator; editing that
// snapshot never mutates the shared profile.
struct TreeSpeciesProfile {
    TreeSpeciesId id = TreeSpeciesId::GenericBroadleaf;
    TrunkProfile trunk;
    CrownProfile crown;
    BranchingProfile branching;
    TreeGrowthParameters growth;
    ThicknessProfile thickness;
    FoliageParameters foliage;
    VariationProfile variation;
    std::array<TreeAgeProfile, kTreeAgeStageCount> ages{};

    bool operator==(const TreeSpeciesProfile&) const = default;
};

} // namespace tree
