#pragma once

namespace tree {

// Growth behaviours operating on the same species/crown/topology pipeline.
// SpaceColonization preserves the existing reference algorithm.
enum class TreeGrowthStrategy {
    SpaceColonization = 0,
    Directional,
    Gravitropic,
    Phototropic,
    Competition,
    Hybrid,
    Count
};

inline const char* treeGrowthStrategyName(TreeGrowthStrategy strategy) {
    switch (strategy) {
        case TreeGrowthStrategy::SpaceColonization: return "Space Colonization";
        case TreeGrowthStrategy::Directional:       return "Directional";
        case TreeGrowthStrategy::Gravitropic:       return "Gravitropic";
        case TreeGrowthStrategy::Phototropic:       return "Phototropic";
        case TreeGrowthStrategy::Competition:       return "Competition";
        case TreeGrowthStrategy::Hybrid:            return "Hybrid";
        default:                                    return "?";
    }
}

} // namespace tree
