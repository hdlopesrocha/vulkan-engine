#include "src/world/trees/species/TreeSpeciesPresets.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "src/world/botanical/BotanicalBarkMaterial.hpp"
#include "src/world/botanical/BotanicalMaterialCatalog.hpp"
#include "src/world/trees/TreeParametersValidator.hpp"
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
    p.materials = BotanicalMaterialCatalog::defaultBinding(profile.id);
    p.season = TreeSeason::Summer;

    p.trunkInitialHeight = profile.trunk.initialHeight;
    p.trunkCurvature = profile.trunk.curvature;
    p.trunkAsymmetry = profile.trunk.asymmetry;
    p.trunkBranchingHeight = profile.trunk.branchingHeight;
    p.trunkIrregularity = profile.trunk.irregularity;
    p.trunkBaseFlare = profile.trunk.baseFlare;
    p.trunkFlareHeight = profile.trunk.flareHeight;
    p.trunkTwist = profile.trunk.twist;
    p.trunkCrossSectionIrregularity = profile.trunk.crossSectionIrregularity;
    p.trunkButtressCount = profile.trunk.buttressCount;
    p.deadBranchFraction = profile.trunk.deadBranchFraction;
    p.brokenBranchFraction = profile.trunk.brokenBranchFraction;
    p.trunkHollowFraction = profile.trunk.hollowFraction;
    p.trunkCavityFraction = profile.trunk.cavityFraction;
    p.trunkKnotTendency = profile.trunk.knotTendency;
    p.trunkClusteredStems = std::max(1, profile.trunk.clusteredStems);

    p.barkType = profile.bark.type;
    p.barkRoughness = profile.bark.roughness;
    p.barkFissureDepth = profile.bark.fissureDepth;
    p.barkFissureFrequency = profile.bark.fissureFrequency;
    p.barkCorkThickness = profile.bark.corkThickness;
    p.barkPeeling = profile.bark.peeling;
    p.barkPlateScale = profile.bark.plateScale;
    p.barkPrimaryColor = profile.bark.primaryColor;
    p.barkSecondaryColor = profile.bark.secondaryColor;
    p.barkMaterialBase = profile.bark.materialBase;
    // Apply the species bark profile's morphology contribution once through
    // the explicit geometry API (twist max); trunkKnotTendency stays governed
    // by the authoritative TrunkProfile assignment above.
    BotanicalBarkMaterial::applyMorphologyToTreeParameters(profile.bark, p);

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

    p.rootsEnabled = profile.roots.enabled;
    p.rootArchitecture = profile.roots.architecture;
    p.rootMode = profile.roots.mode;
    p.rootDepth = profile.roots.depth;
    p.rootSpread = profile.roots.spread;
    p.rootDensity = profile.roots.density;
    p.rootPrimaryCount = profile.roots.primaryCount;
    p.rootSecondaryDensity = profile.roots.secondaryDensity;
    p.rootFineDensity = profile.roots.fineDensity;
    p.rootSurfaceExposure = profile.roots.surfaceExposure;
    p.rootButtressFlare = profile.roots.buttressFlare;
    p.rootButtressHeight = profile.roots.buttressHeight;
    p.rootRadiusScale = profile.roots.radiusScale;
    p.rootTwist = profile.roots.twist;
    p.rootDownwardBias = profile.roots.downwardBias;

    p.flowersEnabled = profile.features.flowersEnabled;
    p.fruitsEnabled = profile.features.fruitsEnabled;
    p.flowerType = profile.features.flowerType;
    p.fruitType = profile.features.fruitType;
    p.flowerColor = profile.features.flowerColor;
    p.fruitColor = profile.features.fruitColor;
    p.flowerSize = profile.features.flowerSize;
    p.fruitSize = profile.features.fruitSize;
    p.flowerDensity = profile.features.flowerDensity;
    p.fruitDensity = profile.features.fruitDensity;
    p.featureClusterRadius = profile.features.clusterRadius;
    p.featureHeightFraction = profile.features.heightFraction;
    p.maxFeatures = profile.features.maxFeatures;
    p.flowerSeason = profile.features.flowerSeason;
    p.fruitSeason = profile.features.fruitSeason;
    p.featureMatureStage = profile.features.matureAgeStage;
    p.fruitPersists = profile.features.fruitPersists;

    p.foliage = profile.foliage;
    p.seed = profile.variation.seed;
    p.individualVariation = profile.variation.individualVariation;
    p.crownVariation = profile.variation.crownVariation;
    p.branchVariation = profile.variation.branchVariation;
    p.foliageVariation = profile.variation.foliageVariation;
    p.variationIntensity = 1.0f;
}

void applyVariation(const TreeSpeciesProfile& profile, TreeParameters& p,
                    int seed, float strengthScale) {
    const float intensity = std::clamp(strengthScale, 0.0f, 2.0f);
    p.seed = seed;
    p.variationIntensity = intensity;
    const float individual = std::max(profile.variation.individualVariation, 0.0f);
    const float crown = (profile.variation.crownVariation +
                         0.6f * individual) * intensity;
    const float branch = (profile.variation.branchVariation +
                          0.6f * individual) * intensity;
    const float foliage = (profile.variation.foliageVariation +
                           0.6f * individual) * intensity;
    const float root = (profile.variation.rootVariation +
                        0.6f * individual) * intensity;
    const float bark = (profile.variation.barkVariation +
                        0.6f * individual) * intensity;
    const float damage = (profile.variation.damageVariation +
                          0.6f * individual) * intensity;
    const float feature = (profile.variation.featureVariation +
                           0.6f * individual) * intensity;
    const std::uint64_t s = static_cast<std::uint64_t>(
        static_cast<std::uint32_t>(seed)) + 0x51ed270bull;
    if (crown > 0.0f) {
        p.crownRadiusXZ = std::max(0.05f, p.crownRadiusXZ *
            (1.0f + 0.18f * crown * signedUnit(s, 1u)));
        p.crownRadiusY = std::max(0.05f, p.crownRadiusY *
            (1.0f + 0.18f * crown * signedUnit(s, 2u)));
        p.crownCenterY = std::max(0.1f, p.crownCenterY *
            (1.0f + 0.08f * crown * signedUnit(s, 3u)));
        p.crownAsymmetry.x += 0.06f * crown * signedUnit(s, 4u);
        p.crownAsymmetry.y += 0.06f * crown * signedUnit(s, 5u);
        p.crownEnvelopeVariation = std::clamp(
            p.crownEnvelopeVariation +
                0.06f * crown * (0.5f + 0.5f * signedUnit(s, 13u)), 0.0f, 1.0f);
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
        p.branching.branchingFrequency = std::clamp(
            p.branching.branchingFrequency +
                0.08f * branch * signedUnit(s, 14u), 0.05f, 1.0f);
        p.trunkCurvature = std::max(0.0f,
            p.trunkCurvature + 0.06f * branch * signedUnit(s, 9u));
        p.rootRadius = std::max(1.0e-4f, p.rootRadius *
            (1.0f + 0.06f * branch * signedUnit(s, 15u)));
        p.trunkTwist = std::max(0.0f, p.trunkTwist +
            0.08f * branch * signedUnit(s, 16u));
    }
    if (foliage > 0.0f) {
        p.foliage.size = std::max(0.004f, p.foliage.size *
            (1.0f + 0.16f * foliage * signedUnit(s, 10u)));
        p.foliage.density = std::clamp(p.foliage.density *
            (1.0f + 0.15f * foliage * signedUnit(s, 11u)), 0.05f, 1.0f);
        p.foliage.maxClusters = std::max(
            1, p.foliage.maxClusters +
                   static_cast<int>(std::lround(
                       18.0f * foliage * signedUnit(s, 12u))));
        p.foliage.leafCurvature = std::clamp(p.foliage.leafCurvature +
            0.05f * foliage * signedUnit(s, 17u), 0.0f, 1.0f);
    }
    if (root > 0.0f && p.rootsEnabled) {
        p.rootSpread = std::max(0.02f, p.rootSpread *
            (1.0f + 0.20f * root * signedUnit(s, 18u)));
        p.rootDepth = std::max(0.02f, p.rootDepth *
            (1.0f + 0.18f * root * signedUnit(s, 19u)));
        p.rootTwist = std::clamp(p.rootTwist +
            0.15f * root * signedUnit(s, 20u), 0.0f, 1.5f);
        p.rootSurfaceExposure = std::clamp(p.rootSurfaceExposure +
            0.10f * root * signedUnit(s, 21u), 0.0f, 1.0f);
        p.rootDensity = std::clamp(p.rootDensity +
            0.12f * root * signedUnit(s, 22u), 0.05f, 1.0f);
        p.rootPrimaryCount = std::clamp(p.rootPrimaryCount +
            static_cast<int>(std::lround(1.0f * root * signedUnit(s, 23u))),
            1, 24);
    }
    if (bark > 0.0f) {
        p.barkRoughness = std::clamp(p.barkRoughness +
            0.12f * bark * signedUnit(s, 24u), 0.0f, 1.0f);
        p.barkFissureDepth = std::clamp(p.barkFissureDepth +
            0.12f * bark * signedUnit(s, 25u), 0.0f, 1.0f);
        p.barkFissureFrequency = std::clamp(p.barkFissureFrequency *
            (1.0f + 0.15f * bark * signedUnit(s, 26u)), 0.5f, 24.0f);
        p.barkCorkThickness = std::clamp(p.barkCorkThickness +
            0.10f * bark * signedUnit(s, 27u), 0.0f, 1.0f);
        p.barkPeeling = std::clamp(p.barkPeeling +
            0.10f * bark * signedUnit(s, 28u), 0.0f, 1.0f);
    }
    if (damage > 0.0f) {
        p.deadBranchFraction = std::clamp(p.deadBranchFraction +
            0.08f * damage * (0.5f + 0.5f * signedUnit(s, 29u)), 0.0f, 0.5f);
        p.brokenBranchFraction = std::clamp(p.brokenBranchFraction +
            0.06f * damage * (0.5f + 0.5f * signedUnit(s, 30u)), 0.0f, 0.5f);
        p.trunkHollowFraction = std::clamp(p.trunkHollowFraction +
            0.06f * damage * (0.5f + 0.5f * signedUnit(s, 31u)), 0.0f, 0.85f);
        p.trunkCavityFraction = std::clamp(p.trunkCavityFraction +
            0.06f * damage * (0.5f + 0.5f * signedUnit(s, 32u)), 0.0f, 0.75f);
        p.trunkKnotTendency = std::clamp(p.trunkKnotTendency +
            0.10f * damage * signedUnit(s, 33u), 0.0f, 1.0f);
    }
    if (feature > 0.0f) {
        p.flowerDensity = std::clamp(p.flowerDensity *
            (1.0f + 0.18f * feature * signedUnit(s, 34u)), 0.0f, 1.0f);
        p.fruitDensity = std::clamp(p.fruitDensity *
            (1.0f + 0.18f * feature * signedUnit(s, 35u)), 0.0f, 1.0f);
        p.flowerSize = std::max(0.05f, p.flowerSize *
            (1.0f + 0.12f * feature * signedUnit(s, 36u)));
        p.fruitSize = std::max(0.05f, p.fruitSize *
            (1.0f + 0.12f * feature * signedUnit(s, 37u)));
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
    p.trunkBaseFlare = std::clamp(p.trunkBaseFlare * age.trunkFlareScale,
                                  0.0f, 1.5f);
    p.rootButtressFlare = std::clamp(
        p.rootButtressFlare * age.trunkFlareScale, 0.0f, 1.5f);
    p.trunkCrossSectionIrregularity = std::clamp(
        p.trunkCrossSectionIrregularity * age.trunkFlareScale, 0.0f, 1.0f);
    p.barkRoughness = std::clamp(p.barkRoughness * age.barkRugosityScale,
                                 0.0f, 1.0f);
    p.barkFissureDepth = std::clamp(p.barkFissureDepth * age.barkRugosityScale,
                                    0.0f, 1.0f);
    p.barkCorkThickness = std::clamp(p.barkCorkThickness * age.barkRugosityScale,
                                     0.0f, 1.0f);
    p.barkPeeling = std::clamp(p.barkPeeling * age.barkRugosityScale, 0.0f, 1.0f);
    p.rootSpread = std::clamp(p.rootSpread * age.rootSpreadScale, 0.02f, 4.0f);
    p.rootDepth = std::clamp(p.rootDepth * age.rootDepthScale, 0.02f, 4.0f);
    p.rootSurfaceExposure = std::clamp(
        p.rootSurfaceExposure * age.rootExposureScale, 0.0f, 1.0f);
    p.deadBranchFraction = std::clamp(
        p.deadBranchFraction * age.deadBranchScale, 0.0f, 0.5f);
    p.brokenBranchFraction = std::clamp(
        p.brokenBranchFraction * age.brokenBranchScale, 0.0f, 0.5f);
    p.trunkHollowFraction = std::clamp(
        p.trunkHollowFraction * age.hollowScale, 0.0f, 0.85f);
    p.trunkCavityFraction = std::clamp(
        p.trunkCavityFraction * age.cavityScale, 0.0f, 0.75f);
    p.crownEnvelopeVariation = std::clamp(
        p.crownEnvelopeVariation * age.crownIrregularityScale, 0.0f, 1.0f);
    p.flowerDensity = std::clamp(p.flowerDensity * age.featureScale, 0.0f, 1.0f);
    p.fruitDensity = std::clamp(p.fruitDensity * age.featureScale, 0.0f, 1.0f);
    p.flowerSize *= age.featureScale;
    p.fruitSize *= age.featureScale;
    p.trunkTwist = std::clamp(p.trunkTwist * age.branchTwistScale, 0.0f, 1.5f);
    if (age.foliageAgeShift != 0.0f) {
        const float shift = std::clamp(age.foliageAgeShift, -0.6f, 0.6f);
        const glm::vec3 target = shift > 0.0f ? p.foliage.oldColor
                                              : p.foliage.youngColor;
        const float blend = std::clamp(std::abs(shift), 0.0f, 0.6f);
        p.foliage.primaryColor = glm::mix(p.foliage.primaryColor, target, blend);
        p.foliage.secondaryColor = glm::mix(p.foliage.secondaryColor, target,
                                            blend * 0.65f);
        p.foliage.sunColor = glm::mix(p.foliage.sunColor, target, blend * 0.4f);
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
    p.trunkInitialHeight = std::clamp(p.trunkInitialHeight, 0.0f, 6.0f);
    p.foliage.size = std::min(p.foliage.size, 0.8f);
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
    applyVariation(profile, params, profile.variation.seed, 1.0f);
}

void applyTreeSpeciesVariation(const TreeSpeciesProfile& profile,
                               TreeParameters& params, int seed,
                               float intensity) {
    applyVariation(profile, params, seed, intensity);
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
    applyVariation(profile, params, seed, 1.0f);
    std::string ignored;
    TreeParametersValidator::sanitize(params, &ignored);
    return params;
}

TreeParameters treeSpecimenParameters(TreeSpeciesId id, TreeAgeStage ageStage,
                                      int seed, TreeSeason season,
                                      float variationIntensity) {
    const TreeSpeciesProfile& profile = TreeSpeciesRegistry::profile(id);
    TreeParameters params;
    applyBaseProfile(profile, params);
    params.ageStage = ageStage == TreeAgeStage::Count
                          ? TreeAgeStage::Mature : ageStage;
    const std::size_t index = static_cast<std::size_t>(params.ageStage);
    applyAge(profile.ages[std::min(index, profile.ages.size() - 1)], params);
    applyVariation(profile, params, seed, variationIntensity);
    params.season = season == TreeSeason::Count ? TreeSeason::Summer : season;
    std::string ignored;
    TreeParametersValidator::sanitize(params, &ignored);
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
    applyVariation(profile, params, seed, 1.0f);
    std::string ignored;
    TreeParametersValidator::sanitize(params, &ignored);
    return params;
}

} // namespace tree
