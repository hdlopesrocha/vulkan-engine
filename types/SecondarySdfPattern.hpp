#pragma once

// Secondary-SDF pattern ids shared by the CPU authoring structs and the
// widgets. The GPU mirror lives in
// shaders/includes/octree/DisplacementField.glsl; keep the two lists in sync.
//
// Types 1..4 are mask patterns (scales / noise), 5..9 are the five Platonic
// solids, and 10..12 are the shared geometric-primitive patterns introduced
// with the sphere/cone/cylinder extension.
namespace secondary_sdf {

inline constexpr int kTexture = 0;
inline constexpr int kTriangles = 1;
inline constexpr int kHexagons = 2;
inline constexpr int kPerlin = 3;
inline constexpr int kVoronoi = 4;
inline constexpr int kTetrahedron = 5;
inline constexpr int kCube = 6;
inline constexpr int kOctahedron = 7;
inline constexpr int kDodecahedron = 8;
inline constexpr int kIcosahedron = 9;
inline constexpr int kSphere = 10;
inline constexpr int kCone = 11;
inline constexpr int kCylinder = 12;
inline constexpr int kCount = 13;

inline constexpr const char* kNames[kCount] = {
    "Texture",
    "Triangular Scales",
    "Hexagonal Scales",
    "Perlin Noise",
    "Voronoi Cells",
    "Tetrahedron",
    "Cube",
    "Octahedron",
    "Dodecahedron",
    "Icosahedron",
    "Sphere",
    "Cone",
    "Cylinder"};

inline const char* name(int type) {
    return (type >= 0 && type < kCount) ? kNames[type] : "?";
}

inline bool isPlatonic(int type) {
    return type >= kTetrahedron && type <= kIcosahedron;
}

// The shared geometric-primitive path: one frame + local SDF per cell.
inline bool isPrimitive(int type) {
    return type >= kSphere && type <= kCylinder;
}

inline bool isGeometric(int type) {
    return type >= kTetrahedron && type < kCount;
}

} // namespace secondary_sdf
