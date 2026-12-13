#pragma once

// Secondary-SDF pattern ids shared by the CPU authoring structs and the
// widgets. The GPU mirror lives in
// shaders/includes/octree/DisplacementField.glsl; keep the two lists in sync.
//
// Types 1..4 are mask patterns (scales / noise), 5..9 are the five Platonic
// solids, 10..12 are the shared geometric-primitive patterns introduced with
// the sphere/cone/cylinder extension, 13 is the stellated icosahedron
// reused from StarIcosahedronDistanceFunction, and 14 is the ridged-noise
// mask added after the solids so existing ids stay stable.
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
inline constexpr int kStarIcosahedron = 13;
inline constexpr int kRidgedNoise = 14;
inline constexpr int kCount = 15;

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
    "Cylinder",
    "Stellated Icosahedron",
    "Ridged Noise"};

// Destination choices for the smooth primitive-to-primitive blend. Index 0 is
// "no blend"; the remaining entries are the solid shapes that share the local
// frame and signed-field path. Masks cannot be blend destinations.
inline constexpr int kBlendTargetIds[] = {
    0, kTetrahedron, kCube, kOctahedron, kDodecahedron,
    kIcosahedron, kStarIcosahedron, kSphere, kCone, kCylinder};
inline constexpr int kBlendTargetCount =
    static_cast<int>(sizeof(kBlendTargetIds) / sizeof(kBlendTargetIds[0]));
inline constexpr const char* kBlendTargetNames[kBlendTargetCount] = {
    "None",
    "Tetrahedron",
    "Cube",
    "Octahedron",
    "Dodecahedron",
    "Icosahedron",
    "Stellated Icosahedron",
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

inline bool isStar(int type) {
    return type == kStarIcosahedron;
}

// Any shape with a signed solid field in the shared local frame. This is the
// set that can participate in smooth primitive-to-primitive blending.
inline bool isSolid(int type) {
    return type >= kTetrahedron && type <= kStarIcosahedron;
}

inline bool isGeometric(int type) {
    return type >= kTetrahedron && type <= kStarIcosahedron;
}

// Map a blend-destination combo index (0 = None) to a pattern id.
inline int blendTargetFromIndex(int index) {
    return (index >= 0 && index < kBlendTargetCount)
        ? kBlendTargetIds[index] : 0;
}

inline int blendTargetIndex(int type) {
    for (int i = 0; i < kBlendTargetCount; ++i) {
        if (kBlendTargetIds[i] == type) return i;
    }
    return 0;
}

} // namespace secondary_sdf
