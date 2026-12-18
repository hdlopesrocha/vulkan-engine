#pragma once

namespace tree {

// Where foliage clusters are placed on the generated skeleton.
enum class FoliageDistributionMode {
    Terminal = 0,
    BranchOrder,
    Whorl,
    AlongBranch,
    Cluster,
    CrownSurface,
    Count
};

inline const char* foliageDistributionName(FoliageDistributionMode mode) {
    switch (mode) {
        case FoliageDistributionMode::Terminal:     return "Terminal branches";
        case FoliageDistributionMode::BranchOrder:  return "Branch order";
        case FoliageDistributionMode::Whorl:        return "Whorls";
        case FoliageDistributionMode::AlongBranch:  return "Along branches";
        case FoliageDistributionMode::Cluster:      return "Clustered";
        case FoliageDistributionMode::CrownSurface: return "Crown surface";
        default:                                    return "?";
    }
}

} // namespace tree
