#pragma once

namespace tree {

// Foliage morphology family. Architectures change cluster placement/extents
// and the intended leaf-card arrangement, while still producing the existing
// FoliageCluster -> instanced FoliageInstance pipeline.
enum class FoliageArchitecture {
    Broadleaf = 0,
    Needles,
    Scale,
    NarrowLeaves,
    Compound,
    Count
};

inline const char* foliageArchitectureName(FoliageArchitecture architecture) {
    switch (architecture) {
        case FoliageArchitecture::Broadleaf:   return "Broadleaf";
        case FoliageArchitecture::Needles:     return "Needles (bundles)";
        case FoliageArchitecture::Scale:       return "Scale foliage";
        case FoliageArchitecture::NarrowLeaves:return "Narrow leaves";
        case FoliageArchitecture::Compound:    return "Compound clusters";
        default:                               return "?";
    }
}

} // namespace tree
