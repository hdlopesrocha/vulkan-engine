#pragma once

namespace tree {

// Silhouette of one foliage volume. Existing values 0..4 are preserved for
// document/ABI compatibility; the botanical values after them add compound,
// serrated, palmate and cordate leaf silhouettes.
enum class FoliageShape {
    Round = 0,
    Elliptic,
    Lanceolate,
    Lobed,
    Needle,
    Compound,
    Serrated,
    Palmate,
    Cordate,
    Paddle,
    Count
};

inline const char* foliageShapeName(FoliageShape shape) {
    switch (shape) {
        case FoliageShape::Round:     return "Round cluster";
        case FoliageShape::Elliptic:  return "Elliptic leaf";
        case FoliageShape::Lanceolate:return "Lanceolate (pointed)";
        case FoliageShape::Lobed:     return "Lobed leaf";
        case FoliageShape::Needle:    return "Needle";
        case FoliageShape::Compound:  return "Compound leaf";
        case FoliageShape::Serrated:  return "Serrated margin";
        case FoliageShape::Palmate:   return "Palmate leaf";
        case FoliageShape::Cordate:   return "Cordate / heart leaf";
        case FoliageShape::Paddle:    return "Paddle / banana leaf";
        default:                      return "?";
    }
}

} // namespace tree
