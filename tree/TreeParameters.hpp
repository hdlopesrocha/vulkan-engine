#pragma once

#include <glm/glm.hpp>

// Tunable inputs of the procedural tree. The generator works in a normalized
// space (root at the origin, +Y up); the scene loader maps that space onto
// world units with a model transformation.
//
// Kept as a plain value type so it can be snapshotted into scene::LoadOptions
// before the content build thread starts (the loader must never read live UI
// state). See SceneManager's LoadOptions comment.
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

// Where inside the crown the attraction points live. `Shell` reproduces the
// paper's "attraction points near the envelope" examples (Fig. 7).
enum class AttractorDistribution {
    Volume = 0,
    Shell,
    Count
};

inline const char* attractorDistributionName(AttractorDistribution distribution) {
    switch (distribution) {
        case AttractorDistribution::Volume: return "Volume";
        case AttractorDistribution::Shell:  return "Shell (near envelope)";
        default:                            return "?";
    }
}

// How a branch's radius decreases from root to tips. Continuous functions
// depend only on the segment depth; discrete ones snap at branch orders, and
// the pipe model derives every radius bottom-up from the child branches.
enum class TaperFunction {
    Exponential = 0,
    Linear,
    Inverse,
    Sigmoid,
    DiscretePerOrder,
    PipeModel,
    DaVinci,
    Count
};

inline const char* taperFunctionName(TaperFunction function) {
    switch (function) {
        case TaperFunction::Exponential:    return "Exponential (per depth)";
        case TaperFunction::Linear:         return "Linear (per depth)";
        case TaperFunction::Inverse:        return "Inverse power";
        case TaperFunction::Sigmoid:        return "Sigmoid";
        case TaperFunction::DiscretePerOrder:return "Discrete (branch order)";
        case TaperFunction::PipeModel:      return "Pipe model (split based)";
        case TaperFunction::DaVinci:        return "Da Vinci (exponent 2.5)";
        default:                            return "?";
    }
}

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

// Surface displacement applied to the foliage volume. All functions bump the
// surface along a direction that can be rotated around the supporting branch.
enum class FoliageBump {
    None = 0,
    Perlin,
    Sine,
    Saw,
    Decay,
    Bell,
    Spikes,
    Count
};

inline const char* foliageBumpName(FoliageBump bump) {
    switch (bump) {
        case FoliageBump::None:   return "None";
        case FoliageBump::Perlin: return "Perlin noise";
        case FoliageBump::Sine:   return "Sine";
        case FoliageBump::Saw:    return "Saw";
        case FoliageBump::Decay:  return "Decay";
        case FoliageBump::Bell:   return "Bell curve";
        case FoliageBump::Spikes: return "Spikes";
        default:                  return "?";
    }
}

// Foliage volumes stamped around branches. The color is a per-cluster HSV tint
// of a green material, blended from two colors by position noise.
struct FoliageParameters {
    bool  enabled = true;
    int   materialIndex = 3; // Grass_001 (green, sampled with triplanar UVs)

    // Placement
    float density = 0.60f;        // fraction of eligible segments that get a volume
    float minDepthFraction = 0.45f; // outer fraction of the skeleton only
    int   minBranchOrder = 1;     // 0 keeps the trunk bare; 1+ skips thick limbs
    float size = 0.06f;           // base radius, normalized units
    float sizeJitter = 0.45f;     // ± fraction
    float lengthScale = 1.3f;     // along the branch
    float widthScale = 1.00f;     // across the branch
    float thickness = 0.55f;      // out of the leaf plane
    float outwardOffset = 0.04f;  // push away from the branch axis
    bool  surfaceOnly = false;    // keep volumes near the crown envelope
    float surfaceThreshold = 0.55f;
    int   maxClusters = 180;
    int   seed = 7;

    // Silhouette
    FoliageShape shape = FoliageShape::Elliptic;

    // Surface bumps
    FoliageBump bump = FoliageBump::Perlin;
    float bumpFrequency = 5.0f;
    float bumpAmplitude = 0.50f;
    float bumpRotationDeg = 0.0f; // around the branch (0 = leaf face, 90 = edge)

    // Color
    glm::vec3 primaryColor{0.16f, 0.42f, 0.07f};
    glm::vec3 secondaryColor{0.45f, 0.68f, 0.12f};
    float colorNoiseFrequency = 0.9f;
    float colorVariation = 0.60f;

    bool operator==(const FoliageParameters&) const = default;
};

struct TreeParameters {
    // ── Crown (attractor cloud) ──────────────────────────────────────────
    // Crown centre, measured from the root (root = 0,0,0).
    CrownShape crownShape = CrownShape::Ellipsoid;
    AttractorDistribution crownDistribution = AttractorDistribution::Volume;
    float crownCenterY   = 1.30f;
    float crownRadiusXZ  = 0.72f;
    float crownRadiusY   = 0.62f;
    float crownFlattenZ  = 1.0f;  // < 1 flattens the crown into a fan/plane
    float crownShellThickness = 0.30f;
    int   attractorCount = 1000;
    int   seed           = 42;

    // ── Space colonization ──────────────────────────────────────────────
    float influenceRadius = 0.42f; // attractors farther than this are ignored
    float killRadius      = 0.16f; // attractors this close to a new branch die
    float segmentLength   = 0.15f; // length of one new branch segment
    float upwardBias      = 0.06f; // added to each growth direction (+Y pull)
    int   maxIterations   = 300;
    int   maxNodes        = 1500;  // hard safety cap for live regeneration

    // ── Branch thickness ────────────────────────────────────────────────
    TaperFunction taperFunction = TaperFunction::Exponential;
    float rootRadius = 0.045f; // radius of the first segment (normalized)
    float taper      = 0.965f; // exponential/discrete ratio per step/order
    float taperRate  = 0.06f;  // linear/inverse/sigmoid rate
    float pipeExponent = 2.3f; // pipe model / Da Vinci exponent
    float minRadius  = 0.020f; // branches never get thinner than this

    // ── Foliage ─────────────────────────────────────────────────────────
    FoliageParameters foliage;

    // ── Scene stamping ──────────────────────────────────────────────────
    // Octree leaf size in world units. Smaller resolves thin branches, at a
    // steep cost in nodes/mesh work; 2.0 is the visual sweet spot.
    float meshMinSize = 2.0f;

    bool operator==(const TreeParameters&) const = default;
};

} // namespace tree
