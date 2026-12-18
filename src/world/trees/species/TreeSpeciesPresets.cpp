#include "src/world/trees/species/TreeSpeciesPresets.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "src/world/trees/species/TreeSpeciesRegistry.hpp"

namespace tree {
namespace {

std::uint64_t splitMix64(std::uint64_t x) {
    x += 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}

float signedUnit(std::uint64_t seed, std::uint32_t salt) {
    const std::uint64_t h = splitMix64(seed ^ (static_cast<std::uint64_t>(salt) << 32u));
    const std::uint32_t bits = static_cast<std::uint32_t>(h >> 40u);
    return (static_cast<float>(bits) / static_cast<float>(0x7FFFFFu)) - 1.0f;
}

void applyBaseProfile(const TreeSpeciesProfile& profile, TreeParameters& p) {
    p = TreeParameters{};
    p.species = profile.id;

    p.trunkInitialHeight = profile.trunk.initialHeight;
    p.trunkCurvature = profile.trunk.curvature;
    p.trunkAsymmetry = profile.trunk.asymmetry;
    p.trunkBranchingHeight = profile.trunk.branchingHeight;
    p.trunkIrregularity = profile.trunk.irregularity;

    p.crownShape = profile.crown.shape;
    p.crownCenterY = profile.crown.centerY;
    p.crownRadiusXZ = profile.crown.width;
    p.crownRadiusY = profile.crown.height * profile.crown.flattening;
    p.crownFlattenZ = profile.crown.depth;
    p.crownAsymmetry = glm::vec2(profile.crown.asymmetryX,
                                 profile.crown.asymmetryZ);
    p.crownEnvelopeVariation = profile.crown.envelopeVariation;
    p.crownDensityDistribution = profile.crown.densityDistribution;
    p.crownShellThickness = profile.crown.shellThickness;
    p.attractorCount = std::max(1, profile.crown.attractorCount);

    p.influenceRadius = profile.growth.influenceRadius;
    p.killRadius = profile.growth.killRadius;
    p.segmentLength = profile.growth.segmentLength;
    p.upwardBias = profile.growth.upwardBias;
    p.growth = profile.growth;

    p.branching = profile.branching;

    p.taperFunction = profile.thickness.taperFunction;
    p.rootRadius = profile.thickness.rootRadius;
    p.minRadius = profile.thickness.minimumRadius;
    p.taper = profile.thickness.taper;
    p.taperRate = profile.thickness.taperRate;
    p.pipeExponent = profile.thickness.pipeExponent;
    p.branchOrderRadiusScale = profile.thickness.branchOrderRadiusScale;
    p.radiusVariation = profile.thickness.radiusVariation;

    p.foliage = profile.foliage;
    p.seed = profile.variation.seed;
    p.individualVariation = profile.variation.individualVariation;
    p.crownVariation = profile.variation.crownVariation;
    p.branchVariation = profile.variation.branchVariation;
    p.foliageVariation = profile.variation.foliageVariation;
}

void applyVariation(const TreeSpeciesProfile& profile, TreeParameters& p,
                    int seed, float strengthScale = 1.0f) {
    p.seed = seed;
    const float individual = std::max(profile.variation.individualVariation, 0.0f);
    const float crown = (profile.variation.crownVariation +
                         0.6f * individual) * strengthScale;
    const float branch = (profile.variation.branchVariation +
                          0.6f * individual) * strengthScale;
    const float foliage = (profile.variation.foliageVariation +
                           0.6f * individual) * strengthScale;
    const std::uint64_t s = static_cast<std::uint64_t>(
        static_cast<std::uint32_t>(seed));
    if (crown > 0.0f) {
        p.crownRadiusXZ = std::max(0.05f, p.crownRadiusXZ *
            (1.0f + 0.18f * crown * signedUnit(s, 1u)));
        p.crownRadiusY = std::max(0.05f, p.crownRadiusY *
            (1.0f + 0.18f * crown * signedUnit(s, 2u)));
        p.crownCenterY = std::max(0.1f, p.crownCenterY *
            (1.0f + 0.08f * crown * signedUnit(s, 3u)));
        p.crownAsymmetry.x += 0.06f * crown * signedUnit(s, 4u);
        p.crownAsymmetry.y += 0.06f * crown * signedUnit(s, 5u);
    }
    if (branch > 0.0f) {
        p.branching.branchAngleDeg = std::clamp(
            p.branching.branchAngleDeg +
                12.0f * branch * signedUnit(s, 6u), 5.0f, 88.0f);
        p.branching.branchCurvature = std::max(0.0f,
            p.branching.branchCurvature +
                0.12f * branch * signedUnit(s, 7u));
        p.branching.branchLengthScale = std::max(0.25f,
            p.branching.branchLengthScale *
                (1.0f + 0.12f * branch * signedUnit(s, 8u)));
        p.trunkCurvature = std::max(0.0f,
            p.trunkCurvature + 0.06f * branch * signedUnit(s, 9u));
    }
    if (foliage > 0.0f) {
        p.foliage.size = std::max(0.01f, p.foliage.size *
            (1.0f + 0.16f * foliage * signedUnit(s, 10u)));
        p.foliage.density = std::clamp(p.foliage.density *
            (1.0f + 0.15f * foliage * signedUnit(s, 11u)), 0.05f, 1.0f);
        p.foliage.maxClusters = std::max(
            1, p.foliage.maxClusters +
                   static_cast<int>(std::lround(
                       18.0f * foliage * signedUnit(s, 12u))));
    }
}

void applyAge(const TreeAgeProfile& age, TreeParameters& p) {
    const float s = age.overallScale;
    p.trunkInitialHeight *= age.trunkHeightScale * s;
    p.rootRadius *= age.trunkRadiusScale * s;
    p.crownCenterY *= age.crownCenterScale * s;
    p.crownRadiusXZ *= age.crownWidthScale * s;
    p.crownRadiusY *= age.crownHeightScale * s;
    p.crownFlattenZ *= age.crownDepthScale;
    p.branching.branchLengthScale *= age.branchLengthScale;
    p.branching.branchAngleDeg *= age.branchAngleScale;
    p.branching.apicalDominance *= age.apicalDominanceScale;
    p.growth.gravity *= age.gravityScale;
    p.maxIterations = std::max(1, static_cast<int>(std::lround(
        static_cast<float>(p.maxIterations) * age.growthIterationScale)));
    p.attractorCount = std::max(1, static_cast<int>(std::lround(
        static_cast<float>(p.attractorCount) * age.attractorCountScale)));
    p.foliage.density = std::clamp(
        p.foliage.density * age.foliageDensityScale, 0.05f, 1.0f);
    p.foliage.size *= age.foliageSizeScale;
    if (p.branching.maxBranchOrder > 0) {
        p.branching.maxBranchOrder = std::max(
            1, p.branching.maxBranchOrder + age.maxBranchOrderDelta);
    }
    // Keep all geometry finite and within generator-safe positive bounds.
    p.trunkInitialHeight = std::max(0.0f, p.trunkInitialHeight);
    p.rootRadius = std::max(1.0e-4f, p.rootRadius);
    p.crownCenterY = std::max(0.1f, p.crownCenterY);
    p.crownRadiusXZ = std::max(0.05f, p.crownRadiusXZ);
    p.crownRadiusY = std::max(0.05f, p.crownRadiusY);
    p.crownFlattenZ = std::clamp(p.crownFlattenZ, 0.02f, 4.0f);
    p.branching.branchAngleDeg = std::clamp(p.branching.branchAngleDeg, 5.0f, 88.0f);
    p.foliage.size = std::max(0.005f, p.foliage.size);
}

} // namespace

void applyTreeAgeProfile(const TreeAgeProfile& age, TreeParameters& params) {
    applyAge(age, params);
}

void applyTreeSpeciesProfile(const TreeSpeciesProfile& profile,
                             TreeAgeStage ageStage, TreeParameters& params) {
    applyBaseProfile(profile, params);
    params.ageStage = ageStage == TreeAgeStage::Count
                          ? TreeAgeStage::Mature : ageStage;
    const std::size_t index = static_cast<std::size_t>(params.ageStage);
    const TreeAgeProfile& age = profile.ages[std::min(
        index, profile.ages.size() - 1)];
    applyAge(age, params);
    applyVariation(profile, params, profile.variation.seed);
}

TreeParameters treeSpeciesParameters(TreeSpeciesId id, TreeAgeStage ageStage,
                                     int seed) {
    const TreeSpeciesProfile& profile = TreeSpeciesRegistry::profile(id);
    TreeParameters params;
    applyBaseProfile(profile, params);
    params.ageStage = ageStage == TreeAgeStage::Count
                          ? TreeAgeStage::Mature : ageStage;
    const std::size_t index = static_cast<std::size_t>(params.ageStage);
    applyAge(profile.ages[std::min(index, profile.ages.size() - 1)], params);
    applyVariation(profile, params, seed);
    return params;
}

void applyTreeSpeciesAge(const TreeSpeciesProfile& profile, float age,
                         TreeParameters& params) {
    const float clamped = std::clamp(age, 0.0f,
        static_cast<float>(kTreeAgeStageCount - 1));
    const int i0 = static_cast<int>(std::floor(clamped));
    const int i1 = std::min(i0 + 1, static_cast<int>(kTreeAgeStageCount - 1));
    const float t = clamped - static_cast<float>(i0);
    const TreeAgeProfile blended = interpolateTreeAgeProfile(
        profile.ages[static_cast<std::size_t>(i0)],
        profile.ages[static_cast<std::size_t>(i1)], t);
    applyAge(blended, params);
}

TreeParameters treeSpeciesParameters(TreeSpeciesId id, float age, int seed) {
    const TreeSpeciesProfile& profile = TreeSpeciesRegistry::profile(id);
    TreeParameters params;
    applyBaseProfile(profile, params);
    applyTreeSpeciesAge(profile, age, params);
    applyVariation(profile, params, seed);
    return params;
}

} // namespace tree
