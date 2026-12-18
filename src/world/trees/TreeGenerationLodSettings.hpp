#pragma once

#include "src/world/trees/TreeGenerationLod.hpp"

namespace tree {

// Effective reductions applied by TreeGenerator when a generation LOD is
// selected. A zero maxBranchOrder means unlimited.
struct TreeGenerationLodSettings {
    float attractorScale = 1.0f;
    float iterationScale = 1.0f;
    float segmentLengthScale = 1.0f;
    float foliageClusterScale = 1.0f;
    int maxBranchOrder = 0;

    bool operator==(const TreeGenerationLodSettings&) const = default;
};

inline TreeGenerationLodSettings treeGenerationLodSettings(TreeGenerationLod lod) {
    switch (lod) {
        case TreeGenerationLod::Medium:
            return {0.60f, 0.75f, 1.25f, 0.60f, 4};
        case TreeGenerationLod::Coarse:
            return {0.30f, 0.50f, 1.60f, 0.30f, 3};
        case TreeGenerationLod::Full:
        default:
            return {1.0f, 1.0f, 1.0f, 1.0f, 0};
    }
}

} // namespace tree
