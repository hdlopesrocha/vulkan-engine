#pragma once

#include <cstddef>

namespace tree {

// Lifecycle stages exposed by species profiles. Age changes procedural
// morphology (trunk, crown, branch order/length, growth and foliage), not a
// uniform post-generation mesh scale.
enum class TreeAgeStage {
    Sapling = 0,
    Young,
    Mature,
    Old,
    Ancient,
    Count
};

inline constexpr std::size_t kTreeAgeStageCount =
    static_cast<std::size_t>(TreeAgeStage::Count);

inline const char* treeAgeStageName(TreeAgeStage stage) {
    switch (stage) {
        case TreeAgeStage::Sapling: return "Sapling";
        case TreeAgeStage::Young:   return "Young";
        case TreeAgeStage::Mature:  return "Mature";
        case TreeAgeStage::Old:     return "Old";
        case TreeAgeStage::Ancient: return "Ancient";
        default:                    return "?";
    }
}

} // namespace tree
