#pragma once

#include <cstdint>

// Reusable GPU SDF graph node operators. The numeric values are packed into
// ProceduralSdfGraphNodeGpu::code.x and mirrored by the constants in
// shaders/includes/procedural/ProceduralSdfGraph.glsl; keep both in lockstep.
enum class ProceduralSdfNodeOp : uint32_t {
    // Domain / instancing nodes: set the local cell transform used by
    // following primitive nodes. Transform, Repeat and Instance nodes are
    // reusable building blocks for scaled/rotated/repeated geometry.
    Transform = 0,
    Repeat = 1,
    Instance = 2,
    ResetDomain = 3,

    // Geometry primitives (signed distance fields, always integer-periodic).
    Sphere = 4,
    RoundBox = 5,
    Box = 6,
    Ellipsoid = 7,
    Capsule = 8,
    Cylinder = 9,
    Cone = 10,
    Torus = 11,
    HexPrism = 12,
    Pebble = 13,
    Crystal = 14,
    Brick = 15,
    Plank = 16,
    Blade = 17,
    Leaf = 18,
    FracturedSolid = 19,

    // Periodic 3D noise operators. With inputA set they displace the input
    // SDF/height; without an input they produce a scalar field.
    NoisePerlin = 20,
    NoiseFbm = 21,
    NoiseRidged = 22,
    NoiseTurbulence = 23,
    NoiseWorley = 24,
    NoiseVoronoi = 25,
    NoiseDirectional = 26,
    NoiseAnisotropic = 27,
    NoiseWave = 28,

    // Material-aware CSG operators over earlier node results.
    CsgUnion = 29,
    CsgSmoothUnion = 30,
    CsgIntersection = 31,
    CsgSmoothIntersection = 32,
    CsgSubtraction = 33,
    CsgSmoothSubtraction = 34,
    CsgMaterialUnion = 35,

    // Multi-scale structural displacement operators.
    Displace = 36,
    Strata = 37,
    Terrace = 38,
    Fracture = 39,
    Erosion = 40,

    // Realism operators (geological, weathering, inclusions, moisture, and
    // manufacturing defects). They carry their own material slot and mask.
    RealismWeathering = 41,
    RealismMoss = 42,
    RealismCracks = 43,
    RealismPuddles = 44,
    RealismWetFilm = 45,
    RealismRust = 46,
    RealismCorrosion = 47,
    RealismInclusions = 48,
    RealismSediment = 49,
    RealismDirectionalWear = 50,
    RealismEdgeWear = 51,
    RealismManufacturingDefects = 52,
    RealismCavityDirt = 53,
    RealismLava = 54,
    RealismMineral = 55,

    // Per-node material assignment/tint.
    MaterialTint = 56,
};

inline constexpr uint32_t kProceduralSdfNodeOpCount = 57u;

const char* proceduralSdfNodeOpName(ProceduralSdfNodeOp op);
const char* proceduralSdfNodeOpCategory(ProceduralSdfNodeOp op);
const char* proceduralSdfNodeOpDescription(ProceduralSdfNodeOp op);
bool proceduralSdfNodeOpFromName(const char* name, ProceduralSdfNodeOp& out);
// Number of required input registers for the first pass of validation:
// 0 for primitives/domain, 1 for unary operators, 2 for CSG.
int proceduralSdfNodeOpRequiredInputs(ProceduralSdfNodeOp op);
// True when the unary input is optional (noise operators can create fields).
bool proceduralSdfNodeOpOptionalInput(ProceduralSdfNodeOp op);
bool proceduralSdfNodeOpIsDomain(ProceduralSdfNodeOp op);
bool proceduralSdfNodeOpIsPrimitive(ProceduralSdfNodeOp op);
bool proceduralSdfNodeOpIsNoise(ProceduralSdfNodeOp op);
bool proceduralSdfNodeOpIsCsg(ProceduralSdfNodeOp op);
bool proceduralSdfNodeOpIsRealism(ProceduralSdfNodeOp op);
bool proceduralSdfNodeOpIsMaterial(ProceduralSdfNodeOp op);
bool proceduralSdfNodeOpIsDisplacement(ProceduralSdfNodeOp op);
// Human-readable parameter names for the node editor parameter banks.
const char* proceduralSdfNodeParamName(ProceduralSdfNodeOp op, int bank,
                                       int component);
