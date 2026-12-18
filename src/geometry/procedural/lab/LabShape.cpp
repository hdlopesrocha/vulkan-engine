#include "src/geometry/procedural/lab/LabShape.hpp"

const char* labShapeName(LabShape shape) {
    switch (shape) {
        case LabShape::Cube: return "Cube";
        case LabShape::RoundedCube: return "Rounded Cube";
        case LabShape::Plane: return "Plane";
        case LabShape::Extend: return "Extend";
        case LabShape::Sphere: return "Sphere";
        case LabShape::Torus: return "Torus";
        case LabShape::Cone: return "Cone";
        case LabShape::Cylinder: return "Cylinder";
        case LabShape::Pyramid: return "Pyramid";
        case LabShape::Rock: return "Rock";
        case LabShape::Tetrahedron: return "Tetrahedron";
        case LabShape::Octahedron: return "Octahedron";
        case LabShape::Dodecahedron: return "Dodecahedron";
        case LabShape::Icosahedron: return "Icosahedron";
        case LabShape::StarIcosahedron: return "Star Icosahedron";
        default: return "Unknown";
    }
}
