#pragma once

#include <cstdint>

// Stable provider kind tag for diagnostics/reporting. No provider behaviour is
// selected by this tag; the virtual contract is uniform.
enum class WildlifeGroundProviderKind : std::uint8_t {
    None = 0,
    HeightFunction = 1,
    ColumnGrid = 2,
    SdfOctree = 3,
    AnalyticPatches = 4,
};

inline const char* wildlifeGroundProviderKindName(
    WildlifeGroundProviderKind kind) {
    switch (kind) {
        case WildlifeGroundProviderKind::None: return "none";
        case WildlifeGroundProviderKind::HeightFunction: return "height_function";
        case WildlifeGroundProviderKind::ColumnGrid: return "column_grid";
        case WildlifeGroundProviderKind::SdfOctree: return "sdf_octree";
        case WildlifeGroundProviderKind::AnalyticPatches:
            return "analytic_patches";
    }
    return "unknown";
}
