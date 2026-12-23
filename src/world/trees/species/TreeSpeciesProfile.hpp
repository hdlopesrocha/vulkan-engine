#pragma once

#include <array>

#include "src/world/trees/FoliageParameters.hpp"
#include "src/world/trees/TreeGrowthParameters.hpp"
#include "src/world/trees/species/BarkProfile.hpp"
#include "src/world/trees/species/BotanicalFeatureProfile.hpp"
#include "src/world/trees/species/BotanicalProfile.hpp"
#include "src/world/trees/species/BranchingProfile.hpp"
#include "src/world/trees/species/CrownProfile.hpp"
#include "src/world/trees/species/RootProfile.hpp"
#include "src/world/trees/species/ThicknessProfile.hpp"
#include "src/world/trees/species/TreeAgeProfile.hpp"
#include "src/world/trees/species/TreeAgeStage.hpp"
#include "src/world/trees/species/TreeSpeciesId.hpp"
#include "src/world/trees/species/TrunkProfile.hpp"
#include "src/world/trees/species/VariationProfile.hpp"

namespace tree {

// Immutable data-driven species description. A profile is copied into a
// per-instance TreeParameters snapshot by the presets/applicator; editing that
// snapshot never mutates the shared profile.
struct TreeSpeciesProfile {
    TreeSpeciesId id = TreeSpeciesId::GenericBroadleaf;
    BotanicalProfile botanical;
    TrunkProfile trunk;
    BarkProfile bark;
    CrownProfile crown;
    BranchingProfile branching;
    TreeGrowthParameters growth;
    ThicknessProfile thickness;
    RootProfile roots;
    FoliageParameters foliage;
    BotanicalFeatureProfile features;
    VariationProfile variation;
    std::array<TreeAgeProfile, kTreeAgeStageCount> ages{};

    bool operator==(const TreeSpeciesProfile&) const = default;
};

} // namespace tree
