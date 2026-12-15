#pragma once

#include <glm/glm.hpp>

#include "AttractorDistribution.hpp"
#include "CrownShape.hpp"
#include "FoliageParameters.hpp"
#include "TaperFunction.hpp"

// Tunable inputs of the procedural tree. The generator works in a normalized
// space (root at the origin, +Y up); the scene loader maps that space onto
// world units with a model transformation.
//
// Kept as a plain value type so it can be snapshotted into scene::LoadOptions
// before the content build thread starts (the loader must never read live UI
// state). See SceneManager's LoadOptions comment.
namespace tree {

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

    // ── Light emission (crown-center light; disabled by default) ─────────
    bool emitLight = false;                    // master toggle
    glm::vec3 lightColor{1.0f, 0.78f, 0.45f}; // warm golden light colour
    float lightIntensity = 400.0f;             // point-light radiance multiplier
    float lightRange = 500.0f;                 // point-light cutoff in world units (0 = unlimited)
    float lightGlow = 1.0f;                    // visible halo radiance multiplier (0..5)

    bool operator==(const TreeParameters&) const = default;

    // True when only the light-emission fields differ, so toggling light
    // settings never rebuilds the skeleton or restamps the octree.
    bool sameGeometry(const TreeParameters& other) const {
        TreeParameters a = *this;
        TreeParameters b = other;
        a.emitLight = b.emitLight = false;
        a.lightColor = b.lightColor = glm::vec3(0.0f);
        a.lightIntensity = b.lightIntensity = 0.0f;
        a.lightRange = b.lightRange = 0.0f;
        a.lightGlow = b.lightGlow = 0.0f;
        return a == b;
    }
};

} // namespace tree
