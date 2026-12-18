#pragma once

namespace tree {

// Shape of the volume that contains the attraction points (the crown).
enum class CrownShape {
    Ellipsoid = 0,
    Sphere,
    Cylinder,
    Cone,
    InvertedCone,
    Teardrop,
    Umbrella,
    Fan,
    Box,
    Count
};

inline const char* crownShapeName(CrownShape shape) {
    switch (shape) {
        case CrownShape::Ellipsoid:   return "Ellipsoid";
        case CrownShape::Sphere:      return "Sphere";
        case CrownShape::Cylinder:    return "Cylinder (columnar)";
        case CrownShape::Cone:        return "Cone (conical)";
        case CrownShape::InvertedCone:return "Inverted cone";
        case CrownShape::Teardrop:    return "Teardrop";
        case CrownShape::Umbrella:    return "Umbrella";
        case CrownShape::Fan:         return "Fan (flattened)";
        case CrownShape::Box:         return "Box";
        default:                      return "?";
    }
}

} // namespace tree
