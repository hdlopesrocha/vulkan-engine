#pragma once

#include <array>
#include <vector>

#include "src/world/trees/TreeBiomeFamily.hpp"
#include "src/world/trees/TreeImpostorForestPatch.hpp"
#include "src/world/trees/TreeImpostorSpot.hpp"

namespace treeimpostor {

// Spots and patches for one tree family. Each spot carries its generation so
// the three generation layers can share one family placement pass and mix
// their variants inside each grove. Returned by findBiomeForests() (see
// TreeImpostor.hpp).
struct FamilyForest {
    treebiome::Family family = treebiome::Family::Cork;
    std::vector<Spot> spots;
    std::vector<ForestPatch> patches;
};

using ForestLayout = std::array<FamilyForest, treebiome::kFamilyCount>;

} // namespace treeimpostor
