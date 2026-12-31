#pragma once

#include <array>

#include <glm/glm.hpp>

#include "src/world/botanical/BotanicalMaterialBinding.hpp"
#include "src/world/trees/AttractorDistribution.hpp"
#include "src/world/trees/AttractorDistributionParameters.hpp"
#include "src/world/trees/BotanicalFeatureType.hpp"
#include "src/world/trees/CrownShape.hpp"
#include "src/world/trees/FoliageParameters.hpp"
#include "src/world/trees/TaperFunction.hpp"
#include "src/world/trees/TreeGenerationLod.hpp"
#include "src/world/trees/TreeGrowthEnvironment.hpp"
#include "src/world/trees/TreeGrowthParameters.hpp"
#include "src/world/trees/TreeSeason.hpp"
#include "src/world/trees/species/BarkType.hpp"
#include "src/world/trees/species/BranchingProfile.hpp"
#include "src/world/trees/species/RootArchitecture.hpp"
#include "src/world/trees/species/RootMode.hpp"
#include "src/world/trees/species/TreeAgeStage.hpp"
#include "src/world/trees/species/TreeSpeciesId.hpp"

// Tunable inputs of the procedural tree. The generator works in a normalized
// space (root at the origin, +Y up); the scene loader maps that space onto
// world units with a model transformation.
//
// Kept as a plain value type so it can be snapshotted into scene::LoadOptions
// before the content build thread starts (the loader must never read live UI
// state). See SceneManager's LoadOptions comment.
namespace tree {

struct TreeParameters {
    // ── Species / lifecycle metadata ─────────────────────────────────────
    TreeSpeciesId species = TreeSpeciesId::GenericBroadleaf;
    TreeAgeStage ageStage = TreeAgeStage::Mature;
    TreeGenerationLod generationLod = TreeGenerationLod::Full;
    TreeSeason season = TreeSeason::Summer;

    // ── Crown (attractor cloud) ──────────────────────────────────────────
    // Crown centre, measured from the root (root = 0,0,0).
    CrownShape crownShape = CrownShape::Ellipsoid;
    AttractorDistribution crownDistribution = AttractorDistribution::Volume;
    AttractorDistributionParameters distributionParams;
    float crownCenterY   = 1.30f;
    float crownRadiusXZ  = 0.72f;
    float crownRadiusY   = 0.62f;
    float crownFlattenZ  = 1.0f;  // < 1 flattens the crown into a fan/plane
    float crownShellThickness = 0.30f;
    glm::vec2 crownAsymmetry{0.0f, 0.0f}; // XZ centre offset in crown radii
    float crownEnvelopeVariation = 0.0f;
    float crownDensityDistribution = 0.0f;
    int   attractorCount = 1000;
    int   seed           = 42;

    // ── Space colonization / growth ──────────────────────────────────────
    float influenceRadius = 0.42f; // attractors farther than this are ignored
    float killRadius      = 0.16f; // attractors this close to a new branch die
    float segmentLength   = 0.15f; // length of one new branch segment
    float upwardBias      = 0.06f; // added to each growth direction (+Y pull)
    int   maxIterations   = 300;
    int   maxNodes        = 1500;  // hard safety cap for live regeneration
    TreeGrowthParameters growth;
    TreeGrowthEnvironment environment;
    BranchingProfile branching;

    // ── Trunk shape ─────────────────────────────────────────────────────
    float trunkInitialHeight = 0.0f; // 0 = legacy auto height
    float trunkCurvature = 0.10f;
    float trunkAsymmetry = 0.0f;
    float trunkBranchingHeight = 0.0f;
    float trunkIrregularity = 1.0f;
    float trunkBaseFlare = 0.0f;     // extra basal radius multiplier
    float trunkFlareHeight = 0.18f;  // fraction of trunk height
    float trunkTwist = 0.0f;         // spiral twist along the stem
    float trunkCrossSectionIrregularity = 0.0f;
    int   trunkButtressCount = 0;
    float trunkHollowFraction = 0.0f;
    float trunkCavityFraction = 0.0f;
    float trunkKnotTendency = 0.0f;
    float deadBranchFraction = 0.0f;
    float brokenBranchFraction = 0.0f;
    int   trunkClusteredStems = 1;

    // ── Bark description ────────────────────────────────────────────────
    BarkType barkType = BarkType::Fissured;
    float barkRoughness = 0.65f;
    float barkFissureDepth = 0.0f;
    float barkFissureFrequency = 4.0f;
    float barkCorkThickness = 0.0f;
    float barkPeeling = 0.0f;
    float barkPlateScale = 1.0f;
    glm::vec3 barkPrimaryColor{0.33f, 0.27f, 0.20f};
    glm::vec3 barkSecondaryColor{0.20f, 0.16f, 0.12f};
    int barkMaterialBase = 30;

    // ── Roots ───────────────────────────────────────────────────────────
    bool rootsEnabled = false;
    RootArchitecture rootArchitecture = RootArchitecture::Lateral;
    RootMode rootMode = RootMode::Both;
    float rootDepth = 0.35f;
    float rootSpread = 0.65f;
    float rootDensity = 0.45f;
    int   rootPrimaryCount = 5;
    float rootSecondaryDensity = 0.6f;
    float rootFineDensity = 0.5f;
    float rootSurfaceExposure = 0.25f;
    float rootButtressFlare = 0.15f;
    float rootButtressHeight = 0.20f;
    float rootRadiusScale = 0.45f;
    float rootTwist = 0.20f;
    float rootDownwardBias = 0.45f;

    // ── Flower / fruit features ─────────────────────────────────────────
    bool flowersEnabled = false;
    bool fruitsEnabled = false;
    BotanicalFeatureType flowerType = BotanicalFeatureType::Blossom;
    BotanicalFeatureType fruitType = BotanicalFeatureType::Berry;
    glm::vec3 flowerColor{0.92f, 0.88f, 0.76f};
    glm::vec3 fruitColor{0.55f, 0.22f, 0.08f};
    float flowerSize = 0.60f;
    float fruitSize = 0.90f;
    float flowerDensity = 0.25f;
    float fruitDensity = 0.35f;
    int   maxFeatures = 32;
    float featureClusterRadius = 0.12f;
    float featureHeightFraction = 0.55f;
    TreeSeason flowerSeason = TreeSeason::Spring;
    TreeSeason fruitSeason = TreeSeason::Autumn;
    bool fruitPersists = false;
    int featureMatureStage = 2;

    // ── Branch thickness ────────────────────────────────────────────────
    TaperFunction taperFunction = TaperFunction::Exponential;
    float rootRadius = 0.045f; // radius of the first segment (normalized)
    float taper      = 0.965f; // exponential/discrete ratio per step/order
    float taperRate  = 0.06f;  // linear/inverse/sigmoid rate
    float pipeExponent = 2.3f; // pipe model / Da Vinci exponent
    float minRadius  = 0.020f; // branches never get thinner than this
    std::array<float, 8> branchOrderRadiusScale{
        1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
    float radiusVariation = 0.0f;

    // ── Individual variation ────────────────────────────────────────────
    float individualVariation = 0.0f;
    float crownVariation = 0.0f;
    float branchVariation = 0.0f;
    float foliageVariation = 0.0f;
    float variationIntensity = 1.0f;

    // ── Foliage ─────────────────────────────────────────────────────────
    FoliageParameters foliage;

    // ── Semantic material identity ──────────────────────────────────────
    // Six canonical tree-material slots (trunk/branch bark, root bark, exposed
    // root, deadwood and detail wood). Empty is the explicit legacy/no-binding
    // state; resolved brush integers and material domains never live here.
    BotanicalMaterialBinding materials;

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

    // Explicit dependency-group comparisons (implemented in TreeParameters.cpp
    // with auditable field lists):
    //  - sameGeometry: fields that can change generated skeleton, topology,
    //    radii/roots/details, foliage placement/extents, feature geometry or
    //    stamped resolution.
    //  - sameMaterial: semantic binding, bark/foliage/feature material and
    //    presentation inputs (excluding the five light fields).
    //  - sameLight: the five crown light-emission fields independently.
    bool sameGeometry(const TreeParameters& other) const;
    bool sameMaterial(const TreeParameters& other) const;
    bool sameLight(const TreeParameters& other) const;
};

} // namespace tree
