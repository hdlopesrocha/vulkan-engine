#pragma once

namespace tree {

// CPU Tree Lab preview modes. The widget draws these in its existing 2D
// skeleton/foliage canvas.
enum class TreePreviewMode {
    AttractorPointCloud = 0,
    CrownEnvelope,
    GrowingSkeleton,
    BranchOrderColors,
    BranchRadius,
    FoliageClusters,
    FinalTree,
    GrowthIteration,
    Count
};

inline const char* treePreviewModeName(TreePreviewMode mode) {
    switch (mode) {
        case TreePreviewMode::AttractorPointCloud: return "Attractor point cloud";
        case TreePreviewMode::CrownEnvelope:       return "Crown envelope";
        case TreePreviewMode::GrowingSkeleton:     return "Growing skeleton";
        case TreePreviewMode::BranchOrderColors:   return "Branch-order colours";
        case TreePreviewMode::BranchRadius:        return "Branch radius";
        case TreePreviewMode::FoliageClusters:     return "Foliage clusters";
        case TreePreviewMode::FinalTree:           return "Final tree";
        case TreePreviewMode::GrowthIteration:     return "Growth iteration";
        default:                                   return "?";
    }
}

} // namespace tree
