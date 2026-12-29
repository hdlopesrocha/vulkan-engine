#pragma once

#include <cstdint>
#include <cstring>

enum class GeologicalInfluenceShape : std::uint8_t {
    WholeMap = 0,
    Circle,
    Ellipse,
    Band,
    Count
};

inline const char* geologicalInfluenceShapeName(
    GeologicalInfluenceShape shape) {
    switch (shape) {
        case GeologicalInfluenceShape::WholeMap: return "Whole Map";
        case GeologicalInfluenceShape::Circle: return "Circle";
        case GeologicalInfluenceShape::Ellipse: return "Ellipse";
        case GeologicalInfluenceShape::Band: return "Band";
        default: return "?";
    }
}

inline const char* geologicalInfluenceShapeKey(
    GeologicalInfluenceShape shape) {
    switch (shape) {
        case GeologicalInfluenceShape::WholeMap: return "whole-map";
        case GeologicalInfluenceShape::Circle: return "circle";
        case GeologicalInfluenceShape::Ellipse: return "ellipse";
        case GeologicalInfluenceShape::Band: return "band";
        default: return "whole-map";
    }
}

inline GeologicalInfluenceShape geologicalInfluenceShapeFromKey(
    const char* key) {
    if (!key) return GeologicalInfluenceShape::WholeMap;
    if (std::strcmp(key, "circle") == 0)
        return GeologicalInfluenceShape::Circle;
    if (std::strcmp(key, "ellipse") == 0)
        return GeologicalInfluenceShape::Ellipse;
    if (std::strcmp(key, "band") == 0) return GeologicalInfluenceShape::Band;
    return GeologicalInfluenceShape::WholeMap;
}
