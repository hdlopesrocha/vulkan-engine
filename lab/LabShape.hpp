#pragma once

#include <cstdint>

// Viewer shapes available in the Procedural Texture Lab. Existing compatible
// TestShape primitives (cube, polyhedra, torus, cone, cylinder, rock) are
// reused through TestObjectCatalog; RoundedCube, Plane, Extend and Sphere are
// small lab-specific SDF constructions built from the shared CPU primitives.
enum class LabShape : uint32_t {
    Cube = 0,
    RoundedCube,
    Plane,
    Extend,
    Sphere,
    Torus,
    Cone,
    Cylinder,
    Pyramid,
    Rock,
    Tetrahedron,
    Octahedron,
    Dodecahedron,
    Icosahedron,
    StarIcosahedron,
    Count,
};

inline constexpr uint32_t kLabShapeCount = static_cast<uint32_t>(LabShape::Count);

const char* labShapeName(LabShape shape);
