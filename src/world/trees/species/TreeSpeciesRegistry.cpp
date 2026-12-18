#include "src/world/trees/species/TreeSpeciesRegistry.hpp"

#include <array>
#include <utility>

namespace tree {
namespace {

TreeAgeProfile ageProfile(float overall, float trunkHeight, float trunkRadius,
                          float crownCenter, float crownWidth,
                          float crownHeight, float crownDepth,
                          float branchLength, float branchAngle,
                          float growthIterations, float attractorCount,
                          float foliageDensity, float foliageSize,
                          float gravity, float apicalDominance,
                          int maxBranchOrderDelta) {
    TreeAgeProfile a;
    a.overallScale = overall;
    a.trunkHeightScale = trunkHeight;
    a.trunkRadiusScale = trunkRadius;
    a.crownCenterScale = crownCenter;
    a.crownWidthScale = crownWidth;
    a.crownHeightScale = crownHeight;
    a.crownDepthScale = crownDepth;
    a.branchLengthScale = branchLength;
    a.branchAngleScale = branchAngle;
    a.growthIterationScale = growthIterations;
    a.attractorCountScale = attractorCount;
    a.foliageDensityScale = foliageDensity;
    a.foliageSizeScale = foliageSize;
    a.gravityScale = gravity;
    a.apicalDominanceScale = apicalDominance;
    a.maxBranchOrderDelta = maxBranchOrderDelta;
    return a;
}

std::array<TreeAgeProfile, kTreeAgeStageCount> defaultAges() {
    return {
        // Sapling
        ageProfile(0.45f, 0.45f, 0.35f, 0.55f, 0.46f, 0.52f, 0.95f,
                   0.72f, 0.82f, 0.46f, 0.42f, 0.45f, 0.68f, 0.60f,
                   1.10f, -2),
        // Young
        ageProfile(0.72f, 0.75f, 0.65f, 0.85f, 0.76f, 0.80f, 1.0f,
                   0.90f, 0.92f, 0.76f, 0.75f, 0.80f, 0.86f, 0.85f,
                   1.05f, -1),
        // Mature
        ageProfile(1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
                   1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
                   1.0f, 0),
        // Old
        ageProfile(1.12f, 1.04f, 1.34f, 1.02f, 1.18f, 1.05f, 1.0f,
                   1.08f, 1.05f, 1.06f, 1.15f, 1.06f, 1.05f, 1.10f,
                   0.90f, 1),
        // Ancient
        ageProfile(1.20f, 1.04f, 1.68f, 0.98f, 1.30f, 1.10f, 1.0f,
                   1.12f, 1.10f, 1.12f, 1.25f, 1.02f, 1.05f, 1.20f,
                   0.80f, 1),
    };
}

FoliageParameters broadleafFoliage(glm::vec3 primary, glm::vec3 secondary,
                                   float density = 0.85f,
                                   int maxClusters = 240) {
    FoliageParameters f;
    f.enabled = true;
    f.architecture = FoliageArchitecture::Broadleaf;
    f.distribution = FoliageDistributionMode::Terminal;
    f.density = density;
    f.minDepthFraction = 0.52f;
    f.minBranchOrder = 1;
    f.size = 0.050f;
    f.sizeJitter = 0.35f;
    f.lengthScale = 1.35f;
    f.widthScale = 1.00f;
    f.thickness = 0.50f;
    f.outwardOffset = 0.035f;
    f.surfaceOnly = true;
    f.surfaceThreshold = 0.46f;
    f.maxClusters = maxClusters;
    f.shape = FoliageShape::Elliptic;
    f.bump = FoliageBump::Perlin;
    f.bumpFrequency = 6.0f;
    f.bumpAmplitude = 0.22f;
    f.primaryColor = primary;
    f.secondaryColor = secondary;
    f.colorNoiseFrequency = 2.4f;
    f.colorVariation = 0.58f;
    f.windResponse = 1.0f;
    return f;
}

FoliageParameters needleFoliage(glm::vec3 primary, glm::vec3 secondary,
                                FoliageDistributionMode distribution,
                                float density = 0.90f,
                                int maxClusters = 220) {
    FoliageParameters f = broadleafFoliage(primary, secondary, density, maxClusters);
    f.architecture = FoliageArchitecture::Needles;
    f.distribution = distribution;
    f.shape = FoliageShape::Needle;
    f.minDepthFraction = 0.34f;
    f.minBranchOrder = 1;
    f.size = 0.058f;
    f.sizeJitter = 0.28f;
    f.lengthScale = 2.05f;
    f.widthScale = 1.18f;
    f.thickness = 0.68f;
    f.outwardOffset = 0.025f;
    f.surfaceOnly = false;
    f.bump = FoliageBump::Perlin;
    f.bumpFrequency = 9.0f;
    f.bumpAmplitude = 0.26f;
    f.bumpRotationDeg = 90.0f;
    f.whorlCount = 5;
    f.whorlSpacing = 0.11f;
    f.alongBranchSpacing = 0.07f;
    f.windResponse = 0.70f;
    return f;
}

TreeSpeciesProfile baseProfile(TreeSpeciesId id) {
    TreeSpeciesProfile p;
    p.id = id;
    p.ages = defaultAges();
    p.foliage = broadleafFoliage(glm::vec3(0.12f, 0.36f, 0.07f),
                                 glm::vec3(0.38f, 0.60f, 0.12f));
    p.growth.strategy = TreeGrowthStrategy::SpaceColonization;
    p.growth.influenceRadius = 0.42f;
    p.growth.killRadius = 0.16f;
    p.growth.segmentLength = 0.15f;
    p.growth.upwardBias = 0.06f;
    p.growth.attractorWeight = 1.0f;
    p.branching.maxBranchOrder = 6;
    p.branching.branchingFrequency = 0.92f;
    p.branching.branchAngleDeg = 46.0f;
    p.branching.branchAngleVariationDeg = 12.0f;
    p.branching.branchCurvature = 0.12f;
    p.branching.branchLengthScale = 1.0f;
    p.branching.branchLengthVariation = 0.08f;
    p.branching.apicalDominance = 0.15f;
    p.branching.lateralBranching = 1.0f;
    p.branching.splitProbability = 0.0f;
    p.thickness.taperFunction = TaperFunction::PipeModel;
    p.thickness.rootRadius = 0.050f;
    p.thickness.minimumRadius = 0.016f;
    p.thickness.pipeExponent = 2.35f;
    p.thickness.taper = 0.968f;
    p.thickness.taperRate = 0.06f;
    p.trunk.initialRadius = p.thickness.rootRadius;
    p.trunk.taper = p.thickness.taper;
    p.trunk.initialHeight = 0.0f;
    p.variation.seed = 42;
    p.variation.individualVariation = 0.12f;
    p.variation.crownVariation = 0.22f;
    p.variation.branchVariation = 0.18f;
    p.variation.foliageVariation = 0.18f;
    return p;
}

void syncTrunkRadius(TreeSpeciesProfile& p, float radius) {
    p.thickness.rootRadius = radius;
    p.trunk.initialRadius = radius;
}

std::array<TreeSpeciesProfile, kTreeSpeciesCount> buildProfiles() {
    std::array<TreeSpeciesProfile, kTreeSpeciesCount> profiles{};

    auto set = [&](TreeSpeciesId id, TreeSpeciesProfile p) {
        p.id = id;
        profiles[static_cast<std::size_t>(id)] = std::move(p);
    };

    // 1. Cork Oak: broad, rounded, thick cork bark trunk, wide age series.
    {
        auto p = baseProfile(TreeSpeciesId::CorkOak);
        p.trunk.initialHeight = 0.86f;
        p.trunk.curvature = 0.12f;
        p.trunk.asymmetry = 0.04f;
        p.trunk.branchingHeight = 0.58f;
        p.trunk.irregularity = 1.1f;
        p.crown.shape = CrownShape::Ellipsoid;
        p.crown.centerY = 1.26f;
        p.crown.width = 0.92f;
        p.crown.height = 0.66f;
        p.crown.depth = 1.0f;
        p.crown.asymmetryX = 0.06f;
        p.crown.asymmetryZ = -0.03f;
        p.crown.envelopeVariation = 0.12f;
        p.crown.attractorCount = 1300;
        p.growth.influenceRadius = 0.46f;
        p.growth.killRadius = 0.16f;
        p.growth.segmentLength = 0.060f;
        p.growth.upwardBias = 0.03f;
        p.branching.maxBranchOrder = 6;
        p.branching.branchAngleDeg = 52.0f;
        p.branching.branchAngleVariationDeg = 16.0f;
        p.branching.branchCurvature = 0.22f;
        p.branching.branchLengthScale = 1.05f;
        p.branching.apicalDominance = 0.10f;
        p.branching.lateralBranching = 1.15f;
        p.branching.branchingFrequency = 0.90f;
        p.thickness.taperFunction = TaperFunction::PipeModel;
        syncTrunkRadius(p, 0.105f);
        p.thickness.minimumRadius = 0.011f;
        p.thickness.pipeExponent = 2.40f;
        p.foliage = broadleafFoliage(glm::vec3(0.10f, 0.30f, 0.06f),
                                     glm::vec3(0.33f, 0.51f, 0.12f),
                                     0.86f, 280);
        p.foliage.architecture = FoliageArchitecture::Broadleaf;
        p.foliage.distribution = FoliageDistributionMode::Terminal;
        p.foliage.minDepthFraction = 0.68f;
        p.foliage.minBranchOrder = 2;
        p.foliage.size = 0.048f;
        p.foliage.lengthScale = 1.30f;
        p.foliage.widthScale = 0.95f;
        p.foliage.bumpFrequency = 7.0f;
        p.foliage.bumpAmplitude = 0.20f;
        p.foliage.seed = 11;
        set(TreeSpeciesId::CorkOak, std::move(p));
    }

    // 2. Holm Oak: dense evergreen rounded crown, smaller leathery leaves.
    {
        auto p = baseProfile(TreeSpeciesId::HolmOak);
        p.trunk.initialHeight = 0.75f;
        p.trunk.curvature = 0.09f;
        p.trunk.branchingHeight = 0.50f;
        p.crown.shape = CrownShape::Ellipsoid;
        p.crown.centerY = 1.18f;
        p.crown.width = 0.82f;
        p.crown.height = 0.70f;
        p.crown.depth = 0.96f;
        p.crown.envelopeVariation = 0.10f;
        p.crown.attractorCount = 1400;
        p.growth.influenceRadius = 0.44f;
        p.growth.killRadius = 0.15f;
        p.growth.segmentLength = 0.058f;
        p.growth.upwardBias = 0.02f;
        p.branching.maxBranchOrder = 6;
        p.branching.branchAngleDeg = 48.0f;
        p.branching.branchAngleVariationDeg = 14.0f;
        p.branching.branchCurvature = 0.18f;
        p.branching.apicalDominance = 0.16f;
        p.branching.lateralBranching = 1.25f;
        p.thickness.taperFunction = TaperFunction::PipeModel;
        syncTrunkRadius(p, 0.090f);
        p.thickness.minimumRadius = 0.010f;
        p.thickness.pipeExponent = 2.30f;
        p.foliage = broadleafFoliage(glm::vec3(0.08f, 0.28f, 0.055f),
                                     glm::vec3(0.28f, 0.47f, 0.10f),
                                     0.94f, 260);
        p.foliage.distribution = FoliageDistributionMode::Cluster;
        p.foliage.minDepthFraction = 0.58f;
        p.foliage.minBranchOrder = 2;
        p.foliage.size = 0.042f;
        p.foliage.clusterGroupCount = 3;
        p.foliage.clusterRadius = 0.16f;
        p.foliage.seed = 13;
        set(TreeSpeciesId::HolmOak, std::move(p));
    }

    // 3. Pedunculate Oak: taller, broad spreading crown and heavier limbs.
    {
        auto p = baseProfile(TreeSpeciesId::PedunculateOak);
        p.trunk.initialHeight = 1.08f;
        p.trunk.curvature = 0.14f;
        p.trunk.asymmetry = 0.03f;
        p.trunk.branchingHeight = 0.74f;
        p.crown.shape = CrownShape::Ellipsoid;
        p.crown.centerY = 1.48f;
        p.crown.width = 1.04f;
        p.crown.height = 0.74f;
        p.crown.depth = 1.0f;
        p.crown.envelopeVariation = 0.14f;
        p.crown.attractorCount = 1500;
        p.growth.influenceRadius = 0.50f;
        p.growth.killRadius = 0.17f;
        p.growth.segmentLength = 0.062f;
        p.growth.upwardBias = 0.05f;
        p.branching.maxBranchOrder = 7;
        p.branching.branchAngleDeg = 56.0f;
        p.branching.branchAngleVariationDeg = 18.0f;
        p.branching.branchCurvature = 0.20f;
        p.branching.branchLengthScale = 1.12f;
        p.branching.apicalDominance = 0.20f;
        p.branching.lateralBranching = 1.20f;
        p.thickness.taperFunction = TaperFunction::PipeModel;
        syncTrunkRadius(p, 0.095f);
        p.thickness.minimumRadius = 0.012f;
        p.thickness.pipeExponent = 2.35f;
        p.foliage = broadleafFoliage(glm::vec3(0.12f, 0.38f, 0.07f),
                                     glm::vec3(0.42f, 0.64f, 0.14f),
                                     0.82f, 300);
        p.foliage.minDepthFraction = 0.48f;
        p.foliage.minBranchOrder = 1;
        p.foliage.size = 0.054f;
        p.foliage.lengthScale = 1.45f;
        p.foliage.widthScale = 1.10f;
        p.foliage.seed = 17;
        set(TreeSpeciesId::PedunculateOak, std::move(p));
    }

    // 4. Maritime Pine: tall straight trunk, conical crown, needle bundles.
    {
        auto p = baseProfile(TreeSpeciesId::MaritimePine);
        p.trunk.initialHeight = 1.25f;
        p.trunk.curvature = 0.05f;
        p.trunk.branchingHeight = 0.88f;
        p.crown.shape = CrownShape::Cone;
        p.crown.centerY = 1.62f;
        p.crown.width = 0.54f;
        p.crown.height = 0.82f;
        p.crown.depth = 1.0f;
        p.crown.envelopeVariation = 0.08f;
        p.crown.attractorCount = 900;
        p.growth.influenceRadius = 0.38f;
        p.growth.killRadius = 0.18f;
        p.growth.segmentLength = 0.065f;
        p.growth.upwardBias = 0.20f;
        p.growth.gravity = 0.05f;
        p.growth.phototropism = 0.25f;
        p.growth.strategy = TreeGrowthStrategy::Phototropic;
        p.branching.maxBranchOrder = 5;
        p.branching.branchingFrequency = 0.78f;
        p.branching.branchAngleDeg = 42.0f;
        p.branching.branchAngleVariationDeg = 11.0f;
        p.branching.branchCurvature = 0.10f;
        p.branching.branchLengthScale = 0.90f;
        p.branching.apicalDominance = 0.55f;
        p.branching.lateralBranching = 0.95f;
        p.thickness.taperFunction = TaperFunction::PipeModel;
        syncTrunkRadius(p, 0.070f);
        p.thickness.minimumRadius = 0.010f;
        p.thickness.pipeExponent = 2.40f;
        p.foliage = needleFoliage(glm::vec3(0.06f, 0.24f, 0.055f),
                                  glm::vec3(0.18f, 0.40f, 0.09f),
                                  FoliageDistributionMode::Whorl, 0.88f, 220);
        p.foliage.whorlCount = 6;
        p.foliage.whorlSpacing = 0.075f;
        p.foliage.seed = 23;
        set(TreeSpeciesId::MaritimePine, std::move(p));
    }

    // 5. Stone Pine: umbrella crown, bare tall trunk, broad top canopy.
    {
        auto p = baseProfile(TreeSpeciesId::StonePine);
        p.trunk.initialHeight = 1.22f;
        p.trunk.curvature = 0.08f;
        p.trunk.asymmetry = 0.02f;
        p.trunk.branchingHeight = 0.98f;
        p.crown.shape = CrownShape::Umbrella;
        p.crown.centerY = 1.72f;
        p.crown.width = 1.08f;
        p.crown.height = 0.44f;
        p.crown.depth = 1.0f;
        p.crown.flattening = 0.92f;
        p.crown.envelopeVariation = 0.10f;
        p.crown.attractorCount = 1100;
        p.growth.influenceRadius = 0.48f;
        p.growth.killRadius = 0.17f;
        p.growth.segmentLength = 0.068f;
        p.growth.upwardBias = 0.08f;
        p.growth.gravity = 0.08f;
        p.branching.maxBranchOrder = 5;
        p.branching.branchingFrequency = 0.72f;
        p.branching.branchAngleDeg = 62.0f;
        p.branching.branchAngleVariationDeg = 14.0f;
        p.branching.branchCurvature = 0.16f;
        p.branching.branchLengthScale = 1.05f;
        p.branching.apicalDominance = 0.38f;
        p.branching.lateralBranching = 1.10f;
        p.thickness.taperFunction = TaperFunction::PipeModel;
        syncTrunkRadius(p, 0.090f);
        p.thickness.minimumRadius = 0.011f;
        p.thickness.pipeExponent = 2.35f;
        p.foliage = needleFoliage(glm::vec3(0.07f, 0.26f, 0.06f),
                                  glm::vec3(0.20f, 0.43f, 0.10f),
                                  FoliageDistributionMode::CrownSurface, 0.82f, 220);
        p.foliage.surfaceOnly = true;
        p.foliage.surfaceThreshold = 0.44f;
        p.foliage.seed = 29;
        set(TreeSpeciesId::StonePine, std::move(p));
    }

    // 6. Cypress: tall narrow columnar crown, compact scale foliage.
    {
        auto p = baseProfile(TreeSpeciesId::Cypress);
        p.trunk.initialHeight = 1.22f;
        p.trunk.curvature = 0.04f;
        p.trunk.branchingHeight = 0.85f;
        p.crown.shape = CrownShape::Cylinder;
        p.crown.centerY = 1.56f;
        p.crown.width = 0.34f;
        p.crown.height = 0.94f;
        p.crown.depth = 1.0f;
        p.crown.envelopeVariation = 0.06f;
        p.crown.attractorCount = 1000;
        p.growth.influenceRadius = 0.40f;
        p.growth.killRadius = 0.16f;
        p.growth.segmentLength = 0.060f;
        p.growth.upwardBias = 0.16f;
        p.growth.phototropism = 0.25f;
        p.growth.strategy = TreeGrowthStrategy::Hybrid;
        p.growth.attractorWeight = 0.90f;
        p.growth.directionalWeight = 0.35f;
        p.growth.direction = glm::vec3(0.0f, 1.0f, 0.0f);
        p.branching.maxBranchOrder = 4;
        p.branching.branchingFrequency = 0.85f;
        p.branching.branchAngleDeg = 26.0f;
        p.branching.branchAngleVariationDeg = 9.0f;
        p.branching.branchCurvature = 0.08f;
        p.branching.branchLengthScale = 0.82f;
        p.branching.apicalDominance = 0.65f;
        p.branching.lateralBranching = 1.05f;
        p.thickness.taperFunction = TaperFunction::PipeModel;
        syncTrunkRadius(p, 0.048f);
        p.thickness.minimumRadius = 0.008f;
        p.thickness.pipeExponent = 2.20f;
        p.foliage = broadleafFoliage(glm::vec3(0.06f, 0.23f, 0.065f),
                                     glm::vec3(0.19f, 0.38f, 0.11f),
                                     0.96f, 230);
        p.foliage.architecture = FoliageArchitecture::Scale;
        p.foliage.distribution = FoliageDistributionMode::AlongBranch;
        p.foliage.shape = FoliageShape::Elliptic;
        p.foliage.minDepthFraction = 0.28f;
        p.foliage.minBranchOrder = 1;
        p.foliage.size = 0.038f;
        p.foliage.lengthScale = 1.05f;
        p.foliage.widthScale = 0.78f;
        p.foliage.thickness = 0.62f;
        p.foliage.surfaceOnly = true;
        p.foliage.surfaceThreshold = 0.42f;
        p.foliage.alongBranchSpacing = 0.065f;
        p.foliage.bump = FoliageBump::Sine;
        p.foliage.bumpFrequency = 5.0f;
        p.foliage.bumpAmplitude = 0.16f;
        p.foliage.windResponse = 0.85f;
        p.foliage.seed = 31;
        set(TreeSpeciesId::Cypress, std::move(p));
    }

    // 7. Willow: weeping pendulous branches, narrow leaves, moisture-loving.
    {
        auto p = baseProfile(TreeSpeciesId::Willow);
        p.trunk.initialHeight = 0.78f;
        p.trunk.curvature = 0.18f;
        p.trunk.asymmetry = 0.06f;
        p.trunk.branchingHeight = 0.48f;
        p.crown.shape = CrownShape::Umbrella;
        p.crown.centerY = 1.30f;
        p.crown.width = 0.96f;
        p.crown.height = 0.62f;
        p.crown.depth = 1.0f;
        p.crown.envelopeVariation = 0.10f;
        p.crown.attractorCount = 1250;
        p.growth.influenceRadius = 0.50f;
        p.growth.killRadius = 0.15f;
        p.growth.segmentLength = 0.064f;
        p.growth.upwardBias = -0.10f;
        p.growth.gravity = 0.26f;
        p.growth.strategy = TreeGrowthStrategy::Gravitropic;
        p.branching.maxBranchOrder = 6;
        p.branching.branchingFrequency = 0.88f;
        p.branching.branchAngleDeg = 44.0f;
        p.branching.branchAngleVariationDeg = 15.0f;
        p.branching.branchCurvature = 0.26f;
        p.branching.branchLengthScale = 1.18f;
        p.branching.branchLengthVariation = 0.12f;
        p.branching.apicalDominance = 0.14f;
        p.branching.lateralBranching = 1.20f;
        p.thickness.taperFunction = TaperFunction::PipeModel;
        syncTrunkRadius(p, 0.066f);
        p.thickness.minimumRadius = 0.009f;
        p.thickness.pipeExponent = 2.25f;
        p.foliage = broadleafFoliage(glm::vec3(0.18f, 0.42f, 0.08f),
                                     glm::vec3(0.48f, 0.67f, 0.17f),
                                     0.88f, 250);
        p.foliage.architecture = FoliageArchitecture::NarrowLeaves;
        p.foliage.distribution = FoliageDistributionMode::AlongBranch;
        p.foliage.shape = FoliageShape::Lanceolate;
        p.foliage.minDepthFraction = 0.36f;
        p.foliage.minBranchOrder = 1;
        p.foliage.size = 0.048f;
        p.foliage.lengthScale = 2.15f;
        p.foliage.widthScale = 0.66f;
        p.foliage.thickness = 0.40f;
        p.foliage.surfaceOnly = false;
        p.foliage.alongBranchSpacing = 0.075f;
        p.foliage.droop = 0.38f;
        p.foliage.bump = FoliageBump::Decay;
        p.foliage.bumpFrequency = 2.2f;
        p.foliage.bumpAmplitude = 0.24f;
        p.foliage.bumpRotationDeg = 90.0f;
        p.foliage.windResponse = 1.35f;
        p.foliage.seed = 37;
        set(TreeSpeciesId::Willow, std::move(p));
    }

    // 8. Birch: slender upright trunk, light airy narrow crown, small leaves.
    {
        auto p = baseProfile(TreeSpeciesId::Birch);
        p.trunk.initialHeight = 1.15f;
        p.trunk.curvature = 0.07f;
        p.trunk.branchingHeight = 0.72f;
        p.crown.shape = CrownShape::Ellipsoid;
        p.crown.centerY = 1.50f;
        p.crown.width = 0.52f;
        p.crown.height = 0.80f;
        p.crown.depth = 1.0f;
        p.crown.envelopeVariation = 0.12f;
        p.crown.attractorCount = 850;
        p.growth.influenceRadius = 0.40f;
        p.growth.killRadius = 0.17f;
        p.growth.segmentLength = 0.062f;
        p.growth.upwardBias = 0.14f;
        p.branching.maxBranchOrder = 6;
        p.branching.branchingFrequency = 0.82f;
        p.branching.branchAngleDeg = 38.0f;
        p.branching.branchAngleVariationDeg = 12.0f;
        p.branching.branchCurvature = 0.12f;
        p.branching.branchLengthScale = 0.92f;
        p.branching.apicalDominance = 0.42f;
        p.branching.lateralBranching = 1.05f;
        p.thickness.taperFunction = TaperFunction::PipeModel;
        syncTrunkRadius(p, 0.042f);
        p.thickness.minimumRadius = 0.008f;
        p.thickness.pipeExponent = 2.20f;
        p.foliage = broadleafFoliage(glm::vec3(0.22f, 0.46f, 0.10f),
                                     glm::vec3(0.58f, 0.72f, 0.20f),
                                     0.80f, 180);
        p.foliage.architecture = FoliageArchitecture::Compound;
        p.foliage.distribution = FoliageDistributionMode::Cluster;
        p.foliage.minDepthFraction = 0.54f;
        p.foliage.minBranchOrder = 2;
        p.foliage.size = 0.036f;
        p.foliage.clusterGroupCount = 4;
        p.foliage.clusterRadius = 0.14f;
        p.foliage.seed = 41;
        set(TreeSpeciesId::Birch, std::move(p));
    }

    // 9. Poplar: fast columnar upright growth, broadleaf canopy.
    {
        auto p = baseProfile(TreeSpeciesId::Poplar);
        p.trunk.initialHeight = 1.20f;
        p.trunk.curvature = 0.06f;
        p.trunk.branchingHeight = 0.78f;
        p.crown.shape = CrownShape::InvertedCone;
        p.crown.centerY = 1.58f;
        p.crown.width = 0.44f;
        p.crown.height = 0.92f;
        p.crown.depth = 1.0f;
        p.crown.envelopeVariation = 0.08f;
        p.crown.attractorCount = 950;
        p.growth.influenceRadius = 0.42f;
        p.growth.killRadius = 0.17f;
        p.growth.segmentLength = 0.066f;
        p.growth.upwardBias = 0.18f;
        p.growth.phototropism = 0.35f;
        p.growth.strategy = TreeGrowthStrategy::Phototropic;
        p.branching.maxBranchOrder = 5;
        p.branching.branchingFrequency = 0.88f;
        p.branching.branchAngleDeg = 32.0f;
        p.branching.branchAngleVariationDeg = 10.0f;
        p.branching.branchCurvature = 0.10f;
        p.branching.branchLengthScale = 0.88f;
        p.branching.apicalDominance = 0.52f;
        p.branching.lateralBranching = 1.10f;
        p.thickness.taperFunction = TaperFunction::PipeModel;
        syncTrunkRadius(p, 0.052f);
        p.thickness.minimumRadius = 0.009f;
        p.thickness.pipeExponent = 2.25f;
        p.foliage = broadleafFoliage(glm::vec3(0.13f, 0.39f, 0.08f),
                                     glm::vec3(0.42f, 0.63f, 0.15f),
                                     0.86f, 230);
        p.foliage.minDepthFraction = 0.42f;
        p.foliage.minBranchOrder = 1;
        p.foliage.size = 0.050f;
        p.foliage.lengthScale = 1.35f;
        p.foliage.widthScale = 1.08f;
        p.foliage.seed = 43;
        set(TreeSpeciesId::Poplar, std::move(p));
    }

    // 10. Olive: gnarled, irregular, low spreading crown, narrow silvery leaves.
    {
        auto p = baseProfile(TreeSpeciesId::Olive);
        p.trunk.initialHeight = 0.62f;
        p.trunk.curvature = 0.30f;
        p.trunk.asymmetry = 0.12f;
        p.trunk.branchingHeight = 0.42f;
        p.trunk.irregularity = 1.4f;
        p.crown.shape = CrownShape::Ellipsoid;
        p.crown.centerY = 1.08f;
        p.crown.width = 0.90f;
        p.crown.height = 0.48f;
        p.crown.depth = 0.92f;
        p.crown.asymmetryX = -0.10f;
        p.crown.asymmetryZ = 0.07f;
        p.crown.envelopeVariation = 0.20f;
        p.crown.attractorCount = 1050;
        p.growth.influenceRadius = 0.46f;
        p.growth.killRadius = 0.16f;
        p.growth.segmentLength = 0.060f;
        p.growth.upwardBias = 0.03f;
        p.growth.gravity = 0.10f;
        p.branching.maxBranchOrder = 5;
        p.branching.branchingFrequency = 0.75f;
        p.branching.branchAngleDeg = 58.0f;
        p.branching.branchAngleVariationDeg = 22.0f;
        p.branching.branchCurvature = 0.34f;
        p.branching.branchLengthScale = 1.0f;
        p.branching.branchLengthVariation = 0.16f;
        p.branching.apicalDominance = 0.20f;
        p.branching.lateralBranching = 1.30f;
        p.branching.branchingFrequency = 0.72f;
        p.thickness.taperFunction = TaperFunction::PipeModel;
        syncTrunkRadius(p, 0.082f);
        p.thickness.minimumRadius = 0.010f;
        p.thickness.pipeExponent = 2.30f;
        p.foliage = broadleafFoliage(glm::vec3(0.22f, 0.34f, 0.14f),
                                     glm::vec3(0.48f, 0.56f, 0.26f),
                                     0.78f, 220);
        p.foliage.architecture = FoliageArchitecture::NarrowLeaves;
        p.foliage.distribution = FoliageDistributionMode::Cluster;
        p.foliage.shape = FoliageShape::Lanceolate;
        p.foliage.minDepthFraction = 0.50f;
        p.foliage.minBranchOrder = 2;
        p.foliage.size = 0.040f;
        p.foliage.lengthScale = 1.70f;
        p.foliage.widthScale = 0.62f;
        p.foliage.thickness = 0.45f;
        p.foliage.clusterGroupCount = 3;
        p.foliage.clusterRadius = 0.15f;
        p.foliage.seed = 47;
        set(TreeSpeciesId::Olive, std::move(p));
    }

    // 11-13. Generic archetypes.
    {
        auto p = baseProfile(TreeSpeciesId::GenericBroadleaf);
        p.crown.centerY = 1.35f;
        p.crown.width = 0.86f;
        p.crown.height = 0.66f;
        p.crown.attractorCount = 1000;
        p.growth.influenceRadius = 0.42f;
        p.growth.killRadius = 0.16f;
        p.growth.segmentLength = 0.070f;
        p.growth.upwardBias = 0.06f;
        syncTrunkRadius(p, 0.052f);
        p.foliage = broadleafFoliage(glm::vec3(0.14f, 0.40f, 0.08f),
                                     glm::vec3(0.45f, 0.66f, 0.15f),
                                     0.80f, 200);
        p.foliage.seed = 7;
        set(TreeSpeciesId::GenericBroadleaf, std::move(p));
    }
    {
        auto p = baseProfile(TreeSpeciesId::GenericConifer);
        p.crown.shape = CrownShape::Cone;
        p.crown.centerY = 1.45f;
        p.crown.width = 0.60f;
        p.crown.height = 0.86f;
        p.crown.attractorCount = 900;
        p.growth.influenceRadius = 0.40f;
        p.growth.killRadius = 0.17f;
        p.growth.segmentLength = 0.065f;
        p.growth.upwardBias = 0.15f;
        p.branching.maxBranchOrder = 5;
        p.branching.apicalDominance = 0.50f;
        p.branching.branchAngleDeg = 40.0f;
        syncTrunkRadius(p, 0.055f);
        p.foliage = needleFoliage(glm::vec3(0.07f, 0.27f, 0.07f),
                                  glm::vec3(0.20f, 0.43f, 0.11f),
                                  FoliageDistributionMode::Whorl, 0.86f, 200);
        p.foliage.seed = 53;
        set(TreeSpeciesId::GenericConifer, std::move(p));
    }
    {
        auto p = baseProfile(TreeSpeciesId::GenericShrub);
        p.trunk.initialHeight = 0.28f;
        p.trunk.branchingHeight = 0.20f;
        p.crown.shape = CrownShape::Fan;
        p.crown.centerY = 0.62f;
        p.crown.width = 0.82f;
        p.crown.height = 0.44f;
        p.crown.depth = 0.22f;
        p.crown.flattening = 0.90f;
        p.crown.attractorCount = 800;
        p.growth.influenceRadius = 0.44f;
        p.growth.killRadius = 0.13f;
        p.growth.segmentLength = 0.056f;
        p.growth.upwardBias = 0.02f;
        p.branching.maxBranchOrder = 4;
        p.branching.branchingFrequency = 0.86f;
        p.branching.branchAngleDeg = 55.0f;
        p.branching.branchCurvature = 0.16f;
        p.branching.apicalDominance = 0.10f;
        p.branching.lateralBranching = 1.25f;
        syncTrunkRadius(p, 0.030f);
        p.thickness.minimumRadius = 0.008f;
        p.foliage = broadleafFoliage(glm::vec3(0.15f, 0.38f, 0.08f),
                                     glm::vec3(0.46f, 0.65f, 0.16f),
                                     0.86f, 180);
        p.foliage.minDepthFraction = 0.35f;
        p.foliage.minBranchOrder = 1;
        p.foliage.size = 0.048f;
        p.foliage.surfaceOnly = false;
        p.foliage.seed = 59;
        set(TreeSpeciesId::GenericShrub, std::move(p));
    }
    return profiles;
}

} // namespace

const TreeSpeciesProfile& TreeSpeciesRegistry::profile(TreeSpeciesId id) {
    static const std::array<TreeSpeciesProfile, kTreeSpeciesCount> profiles =
        buildProfiles();
    const std::size_t index = static_cast<std::size_t>(id);
    if (index >= profiles.size())
        return profiles[static_cast<std::size_t>(TreeSpeciesId::GenericBroadleaf)];
    return profiles[index];
}

std::span<const TreeSpeciesProfile> TreeSpeciesRegistry::profiles() {
    static const std::array<TreeSpeciesProfile, kTreeSpeciesCount> built =
        buildProfiles();
    return std::span<const TreeSpeciesProfile>(built.data(), built.size());
}

bool TreeSpeciesRegistry::contains(TreeSpeciesId id) {
    return static_cast<std::size_t>(id) < kTreeSpeciesCount;
}

} // namespace tree
