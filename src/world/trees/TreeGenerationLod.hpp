#pragma once

namespace tree {

// Generation detail tier, independent from rendering LOD (SDF branches, cards
// and impostor distance). Coarser tiers reduce skeleton/foliage generation
// work while preserving the species silhouette.
enum class TreeGenerationLod {
    Full = 0,
    Medium,
    Coarse,
    Count
};

inline const char* treeGenerationLodName(TreeGenerationLod lod) {
    switch (lod) {
        case TreeGenerationLod::Full:   return "Full";
        case TreeGenerationLod::Medium: return "Medium";
        case TreeGenerationLod::Coarse: return "Coarse";
        default:                        return "?";
    }
}

} // namespace tree
