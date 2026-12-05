#pragma once

namespace tree {

// Silhouette of one foliage volume. A volume is an oriented, tapered leaf-ish
// blob attached to a branch; at this scale it reads as a leaf cluster.
enum class FoliageShape {
    Round = 0,
    Elliptic,
    Lanceolate,
    Lobed,
    Needle,
    Count
};

inline const char* foliageShapeName(FoliageShape shape) {
    switch (shape) {
        case FoliageShape::Round:     return "Round cluster";
        case FoliageShape::Elliptic:  return "Elliptic leaf";
        case FoliageShape::Lanceolate:return "Lanceolate (pointed)";
        case FoliageShape::Lobed:     return "Lobed leaf";
        case FoliageShape::Needle:    return "Needle";
        default:                      return "?";
    }
}

} // namespace tree
