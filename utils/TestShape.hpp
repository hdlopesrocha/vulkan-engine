#pragma once

// Procedural test shapes for TestScene. Adding a new shape needs a new enum
// value, a display name in kTestShapeNames, and a switch case in
// TestObjectCatalog::applyTestObjectAt.
enum class TestShape {
    Tetrahedron = 0,
    Octrahedron,
    Dodecahedron,
    Icosahedron,
    StarTetrahedron,
    StarOctahedron,
    StarDodecahedron,
    StarIcosahedron,
    StarHexahedron,
    Pyramid,
    Torus,
    Cone,
    Cylinder,
    TaperedCylinder,
    TaperedCapsule,
    Mirror,
    PerlinDistort,
    PerlinCarve,
    SineDistort,
    VoronoiDistort,
    VoronoiDistortInverse,
    SvgExtrusion,
    SdfGivenCube,
    VideoCube,
    SweptOctrahedron,
    DirectionalSphereTriangles,
    DirectionalSphereHexagons,
    DirectionalSpherePerlin,
    DirectionalSphereVoronoi,
    DirectionalSphereTetrahedron,
    DirectionalSphereCube,
    DirectionalSphereOctahedron,
    DirectionalSphereDodecahedron,
    DirectionalSphereIcosahedron,
    CubeProjectionX,
    CubeProjectionY,
    CubeProjectionZ,
    CubeAngular,
    Interpolation,
    ObjMesh,
    Twist,
    Bend,
    Extrude,
    Revolve,
    Rock,
    GeneratedTree,
    Count
};
// Dropdown labels for TestShape, in enum order.
inline constexpr const char* kTestShapeNames[] = {
    "Tetrahedron", "Octahedron", "Dodecahedron", "Icosahedron",
    "Star Tetrahedron", "Star Octahedron", "Star Dodecahedron",
    "Star Icosahedron", "Star Hexahedron", "Pyramid", "Torus", "Cone",
    "Cylinder", "Tapered Cylinder", "Tapered Capsule", "Mirror",
    "Perlin Distort", "Perlin Carve", "Sine Distort", "Voronoi Distort",
    "Voronoi Distort Inverse", "SVG Extrusion", "SDF-Given Cube",
    "Video Cube", "Swept Octahedron", "Directional Sphere: Triangles",
    "Directional Sphere: Hexagons", "Directional Sphere: Perlin",
    "Directional Sphere: Voronoi", "Directional Sphere: Tetrahedron",
    "Directional Sphere: Cube", "Directional Sphere: Octahedron",
    "Directional Sphere: Dodecahedron", "Directional Sphere: Icosahedron",
    "Cube Projection X", "Cube Projection Y", "Cube Projection Z",
    "Cube Angular", "Interpolation", "OBJ Mesh", "Twist", "Bend",
    "Extrude", "Revolve", "Rock", "Generated Tree"
};
static_assert(sizeof(kTestShapeNames) / sizeof(kTestShapeNames[0]) ==
              static_cast<size_t>(TestShape::Count),
              "kTestShapeNames must match TestShape::Count");

