#include "src/world/trees/TreeGenerationConfig.hpp"

#include <bit>
#include <cstdint>
#include <string>

#include "src/world/botanical/BotanicalMaterialBinding.hpp"

namespace tree {
namespace {

struct Hasher {
    std::uint64_t hash = 1469598103934665603ull;

    void mix(std::uint64_t value) {
        hash ^= value;
        hash *= 1099511628211ull;
    }
    void mixInt(int value) { mix(static_cast<std::uint64_t>(
        static_cast<std::uint32_t>(value))); }
    void mixUInt(unsigned value) { mix(static_cast<std::uint64_t>(value)); }
    void mixBool(bool value) { mix(value ? 1ull : 0ull); }
    void mixFloat(float value) {
        mix(static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(value)));
    }
    void mixVec2(const glm::vec2& v) { mixFloat(v.x); mixFloat(v.y); }
    void mixVec3(const glm::vec3& v) {
        mixFloat(v.x); mixFloat(v.y); mixFloat(v.z);
    }
    void mixNoise(const TreeNoiseParameters& n) {
        mixInt(static_cast<int>(n.type));
        mixFloat(n.frequency);
        mixFloat(n.amplitude);
        mixInt(n.octaves);
        mixFloat(n.lacunarity);
        mixFloat(n.persistence);
        mixFloat(n.bias);
        mixFloat(n.strength);
        mixUInt(n.seed);
        mixVec3(n.direction);
        mixBool(n.normalize);
    }
    void mixMask(const AttractorMask& m) {
        mixBool(m.useCrownEnvelope);
        mixBool(m.surfaceOnly);
        mixFloat(m.surfaceThreshold);
        mixBool(m.useHeight);
        mixFloat(m.minHeight);
        mixFloat(m.maxHeight);
        mixBool(m.useHorizontal);
        mixFloat(m.minRadius);
        mixFloat(m.maxRadius);
        mixBool(m.useDirection);
        mixVec3(m.direction);
        mixFloat(m.minDirectionCos);
        mixBool(m.useLight);
        mixFloat(m.minLight);
        mixBool(m.useEnvironment);
        mixFloat(m.minMoisture);
        mixFloat(m.minSoil);
        mixBool(m.useProcedural);
        mixNoise(m.proceduralNoise);
        mixFloat(m.proceduralThreshold);
        mixBool(m.invertProcedural);
    }
    void mixGrowth(const TreeGrowthParameters& g) {
        mixInt(static_cast<int>(g.strategy));
        mixFloat(g.influenceRadius);
        mixFloat(g.killRadius);
        mixFloat(g.segmentLength);
        mixFloat(g.upwardBias);
        mixVec3(g.direction);
        mixVec3(g.speciesDirection);
        mixFloat(g.attractorWeight);
        mixFloat(g.directionalWeight);
        mixFloat(g.speciesDirectionWeight);
        mixFloat(g.gravity);
        mixFloat(g.phototropism);
        mixFloat(g.competitionWeight);
        mixFloat(g.environmentalSensitivity);
    }
    void mixEnvironment(const TreeGrowthEnvironment& e) {
        mixBool(e.enabled);
        mixVec3(e.lightDirection);
        mixFloat(e.lightIntensity);
        mixFloat(e.lightVariation);
        mixFloat(e.lightSeed);
        mixVec3(e.windDirection);
        mixFloat(e.windIntensity);
        mixFloat(e.windVariation);
        mixFloat(e.moisture);
        mixFloat(e.soilQuality);
        mixFloat(e.availableSpace);
        mixFloat(e.neighbourDensity);
        mixVec3(e.terrainNormal);
    }
    void mixBranching(const BranchingProfile& b) {
        mixInt(b.maxBranchOrder);
        mixFloat(b.branchingFrequency);
        mixFloat(b.branchAngleDeg);
        mixFloat(b.branchAngleVariationDeg);
        mixFloat(b.branchCurvature);
        mixFloat(b.branchLengthScale);
        mixFloat(b.branchLengthVariation);
        mixFloat(b.apicalDominance);
        mixFloat(b.lateralBranching);
        mixFloat(b.orderDistributionBias);
        mixFloat(b.splitProbability);
    }
    void mixFoliage(const FoliageParameters& f) {
        mixBool(f.enabled);
        mixInt(f.materialIndex);
        mixFloat(f.density);
        mixFloat(f.minDepthFraction);
        mixInt(f.minBranchOrder);
        mixFloat(f.size);
        mixFloat(f.sizeJitter);
        mixFloat(f.lengthScale);
        mixFloat(f.widthScale);
        mixFloat(f.thickness);
        mixFloat(f.outwardOffset);
        mixBool(f.surfaceOnly);
        mixFloat(f.surfaceThreshold);
        mixInt(f.maxClusters);
        mixInt(f.seed);
        mixInt(static_cast<int>(f.architecture));
        mixInt(static_cast<int>(f.distribution));
        mixInt(f.whorlCount);
        mixFloat(f.whorlSpacing);
        mixFloat(f.alongBranchSpacing);
        mixFloat(f.clusterRadius);
        mixInt(f.clusterGroupCount);
        mixFloat(f.orientationVariation);
        mixFloat(f.droop);
        mixFloat(f.windResponse);
        mixFloat(f.seasonalDrop);
        mixVec3(f.autumnColor);
        mixFloat(f.autumnMix);
        mixInt(static_cast<int>(f.shape));
        mixInt(static_cast<int>(f.bump));
        mixFloat(f.bumpFrequency);
        mixFloat(f.bumpAmplitude);
        mixFloat(f.bumpRotationDeg);
        mixVec3(f.primaryColor);
        mixVec3(f.secondaryColor);
        mixFloat(f.colorNoiseFrequency);
        mixFloat(f.colorVariation);
        mixFloat(f.marginSerration);
        mixFloat(f.tipPointedness);
        mixFloat(f.leafCurvature);
        mixFloat(f.midribDepth);
        mixFloat(f.veinDensity);
        mixInt(f.compoundLeaflets);
        mixFloat(f.innerDensity);
        mixFloat(f.outerDensity);
        mixFloat(f.sunDensity);
        mixFloat(f.shadowDensity);
        mixFloat(f.orientationTilt);
        mixFloat(f.clusterOverlap);
        mixFloat(f.leafAttachAngleDeg);
        mixVec3(f.youngColor);
        mixVec3(f.oldColor);
        mixVec3(f.sunColor);
        mixVec3(f.shadowColor);
        mixVec3(f.springColor);
        mixVec3(f.winterColor);
        mixFloat(f.springDensityScale);
        mixFloat(f.autumnDensityScale);
        mixFloat(f.winterDensityScale);
        mixBool(f.evergreen);
    }
};

constexpr std::uint64_t kGeometryConfigDomainTag = 0x47454f4d54524545ull;
constexpr std::uint64_t kMaterialConfigDomainTag = 0x4d41544554524545ull;

// Length-prefixed byte hash for semantic identity strings (never hashes the
// std::string object representation, capacity or null terminator).
void mixString(Hasher& h, const std::string& value) {
    h.mix(static_cast<std::uint64_t>(value.size()));
    for (unsigned char byte : value)
        h.mix(static_cast<std::uint64_t>(byte));
}

void mixBinding(Hasher& h, const BotanicalMaterialBinding& binding) {
    const std::string* slots[6] = {
        &binding.trunkBark, &binding.branchBark, &binding.rootBark,
        &binding.exposedRoot, &binding.deadwood, &binding.detailWood};
    for (unsigned slot = 0; slot < 6u; ++slot) {
        h.mixUInt(slot);
        mixString(h, *slots[slot]);
    }
}

// Geometry-only foliage field group mirrored by TreeParameters::sameGeometry.
void mixGeometryFoliage(Hasher& h, const FoliageParameters& f) {
    h.mixBool(f.enabled);
    h.mixFloat(f.density);
    h.mixFloat(f.minDepthFraction);
    h.mixInt(f.minBranchOrder);
    h.mixFloat(f.size);
    h.mixFloat(f.sizeJitter);
    h.mixFloat(f.lengthScale);
    h.mixFloat(f.widthScale);
    h.mixFloat(f.thickness);
    h.mixFloat(f.outwardOffset);
    h.mixBool(f.surfaceOnly);
    h.mixFloat(f.surfaceThreshold);
    h.mixInt(f.maxClusters);
    h.mixInt(f.seed);
    h.mixInt(static_cast<int>(f.architecture));
    h.mixInt(static_cast<int>(f.distribution));
    h.mixInt(f.whorlCount);
    h.mixFloat(f.whorlSpacing);
    h.mixFloat(f.alongBranchSpacing);
    h.mixFloat(f.clusterRadius);
    h.mixInt(f.clusterGroupCount);
    h.mixFloat(f.orientationVariation);
    h.mixFloat(f.droop);
    h.mixFloat(f.seasonalDrop);
    h.mixInt(static_cast<int>(f.shape));
    h.mixFloat(f.innerDensity);
    h.mixFloat(f.outerDensity);
    h.mixFloat(f.sunDensity);
    h.mixFloat(f.shadowDensity);
    h.mixFloat(f.orientationTilt);
    h.mixFloat(f.clusterOverlap);
    h.mixFloat(f.springDensityScale);
    h.mixFloat(f.autumnDensityScale);
    h.mixFloat(f.winterDensityScale);
    h.mixBool(f.evergreen);
}

// Material/presentation foliage field group mirrored by
// TreeParameters::sameMaterial.
void mixMaterialFoliage(Hasher& h, const FoliageParameters& f) {
    h.mixInt(f.materialIndex);
    h.mixFloat(f.windResponse);
    h.mixVec3(f.autumnColor);
    h.mixFloat(f.autumnMix);
    h.mixInt(static_cast<int>(f.bump));
    h.mixFloat(f.bumpFrequency);
    h.mixFloat(f.bumpAmplitude);
    h.mixFloat(f.bumpRotationDeg);
    h.mixVec3(f.primaryColor);
    h.mixVec3(f.secondaryColor);
    h.mixFloat(f.colorNoiseFrequency);
    h.mixFloat(f.colorVariation);
    h.mixFloat(f.marginSerration);
    h.mixFloat(f.tipPointedness);
    h.mixFloat(f.leafCurvature);
    h.mixFloat(f.midribDepth);
    h.mixFloat(f.veinDensity);
    h.mixInt(f.compoundLeaflets);
    h.mixFloat(f.leafAttachAngleDeg);
    h.mixVec3(f.youngColor);
    h.mixVec3(f.oldColor);
    h.mixVec3(f.sunColor);
    h.mixVec3(f.shadowColor);
    h.mixVec3(f.springColor);
    h.mixVec3(f.winterColor);
}

} // namespace

TreeGenerationConfig treeGenerationConfig(const TreeParameters& p) {
    Hasher h;
    h.mixInt(static_cast<int>(p.species));
    h.mixInt(static_cast<int>(p.ageStage));
    h.mixInt(static_cast<int>(p.generationLod));
    h.mixInt(static_cast<int>(p.season));
    h.mixInt(static_cast<int>(p.crownShape));
    h.mixInt(static_cast<int>(p.crownDistribution));
    h.mixFloat(p.crownCenterY);
    h.mixFloat(p.crownRadiusXZ);
    h.mixFloat(p.crownRadiusY);
    h.mixFloat(p.crownFlattenZ);
    h.mixFloat(p.crownShellThickness);
    h.mixVec2(p.crownAsymmetry);
    h.mixFloat(p.crownEnvelopeVariation);
    h.mixFloat(p.crownDensityDistribution);
    h.mixInt(p.attractorCount);
    h.mixInt(p.seed);
    h.mixFloat(p.influenceRadius);
    h.mixFloat(p.killRadius);
    h.mixFloat(p.segmentLength);
    h.mixFloat(p.upwardBias);
    h.mixInt(p.maxIterations);
    h.mixInt(p.maxNodes);
    h.mixGrowth(p.growth);
    h.mixEnvironment(p.environment);
    h.mixBranching(p.branching);
    h.mixFloat(p.trunkInitialHeight);
    h.mixFloat(p.trunkCurvature);
    h.mixFloat(p.trunkAsymmetry);
    h.mixFloat(p.trunkBranchingHeight);
    h.mixFloat(p.trunkIrregularity);
    h.mixFloat(p.trunkBaseFlare);
    h.mixFloat(p.trunkFlareHeight);
    h.mixFloat(p.trunkTwist);
    h.mixFloat(p.trunkCrossSectionIrregularity);
    h.mixInt(p.trunkButtressCount);
    h.mixFloat(p.trunkHollowFraction);
    h.mixFloat(p.trunkCavityFraction);
    h.mixFloat(p.trunkKnotTendency);
    h.mixFloat(p.deadBranchFraction);
    h.mixFloat(p.brokenBranchFraction);
    h.mixInt(p.trunkClusteredStems);
    h.mixInt(static_cast<int>(p.barkType));
    h.mixFloat(p.barkRoughness);
    h.mixFloat(p.barkFissureDepth);
    h.mixFloat(p.barkFissureFrequency);
    h.mixFloat(p.barkCorkThickness);
    h.mixFloat(p.barkPeeling);
    h.mixFloat(p.barkPlateScale);
    h.mixVec3(p.barkPrimaryColor);
    h.mixVec3(p.barkSecondaryColor);
    h.mixInt(p.barkMaterialBase);
    h.mixBool(p.rootsEnabled);
    h.mixInt(static_cast<int>(p.rootArchitecture));
    h.mixInt(static_cast<int>(p.rootMode));
    h.mixFloat(p.rootDepth);
    h.mixFloat(p.rootSpread);
    h.mixFloat(p.rootDensity);
    h.mixInt(p.rootPrimaryCount);
    h.mixFloat(p.rootSecondaryDensity);
    h.mixFloat(p.rootFineDensity);
    h.mixFloat(p.rootSurfaceExposure);
    h.mixFloat(p.rootButtressFlare);
    h.mixFloat(p.rootButtressHeight);
    h.mixFloat(p.rootRadiusScale);
    h.mixFloat(p.rootTwist);
    h.mixFloat(p.rootDownwardBias);
    h.mixBool(p.flowersEnabled);
    h.mixBool(p.fruitsEnabled);
    h.mixInt(static_cast<int>(p.flowerType));
    h.mixInt(static_cast<int>(p.fruitType));
    h.mixVec3(p.flowerColor);
    h.mixVec3(p.fruitColor);
    h.mixFloat(p.flowerSize);
    h.mixFloat(p.fruitSize);
    h.mixFloat(p.flowerDensity);
    h.mixFloat(p.fruitDensity);
    h.mixInt(p.maxFeatures);
    h.mixFloat(p.featureClusterRadius);
    h.mixFloat(p.featureHeightFraction);
    h.mixInt(static_cast<int>(p.flowerSeason));
    h.mixInt(static_cast<int>(p.fruitSeason));
    h.mixBool(p.fruitPersists);
    h.mixInt(p.featureMatureStage);
    h.mixInt(static_cast<int>(p.taperFunction));
    h.mixFloat(p.rootRadius);
    h.mixFloat(p.taper);
    h.mixFloat(p.taperRate);
    h.mixFloat(p.pipeExponent);
    h.mixFloat(p.minRadius);
    for (float scale : p.branchOrderRadiusScale) h.mixFloat(scale);
    h.mixFloat(p.radiusVariation);
    h.mixFloat(p.individualVariation);
    h.mixFloat(p.crownVariation);
    h.mixFloat(p.branchVariation);
    h.mixFloat(p.foliageVariation);
    h.mixFloat(p.variationIntensity);
    h.mixFoliage(p.foliage);
    h.mixFloat(p.meshMinSize);
    h.mixBool(p.emitLight);
    h.mixVec3(p.lightColor);
    h.mixFloat(p.lightIntensity);
    h.mixFloat(p.lightRange);
    h.mixFloat(p.lightGlow);

    const AttractorDistributionParameters& d = p.distributionParams;
    h.mixBool(d.deriveMinimumSeparation);
    h.mixFloat(d.minimumSeparation);
    h.mixInt(d.blueNoiseAttempts);
    h.mixInt(d.stratifiedCells);
    h.mixFloat(d.stratifiedJitter);
    h.mixInt(d.clusterCount);
    h.mixFloat(d.clusterRadius);
    h.mixFloat(d.clusterDensity);
    h.mixFloat(d.clusterVariation);
    h.mixFloat(d.hybridVolume);
    h.mixFloat(d.hybridShell);
    h.mixFloat(d.hybridUniformRandom);
    h.mixFloat(d.hybridBlueNoise);
    h.mixFloat(d.hybridStratified);
    h.mixFloat(d.hybridPerlin);
    h.mixFloat(d.hybridFbm);
    h.mixFloat(d.hybridClustered);
    h.mixBool(d.densityModulationEnabled);
    h.mixNoise(d.densityNoise);
    h.mixFloat(d.densityNormalizationStrength);
    h.mixBool(d.normalizeDensity);
    h.mixBool(d.targetAcceptedCount);
    h.mixInt(d.targetAccepted);
    h.mixInt(d.candidateBudget);
    h.mixNoise(d.displacementNoise);
    h.mixFloat(d.displacementAmplitude);
    h.mixBool(d.independentDisplacementChannels);
    h.mixFloat(d.secondaryDisplacementFrequency);
    h.mixMask(d.mask);
    return TreeGenerationConfig{h.hash};
}

TreeGenerationConfig treeGeometryConfig(const TreeParameters& p) {
    Hasher h;
    h.mix(kGeometryConfigDomainTag);
    h.mixUInt(kTreeGeometryConfigRevision);

    // Identity / lifecycle context.
    h.mixInt(static_cast<int>(p.species));
    h.mixInt(static_cast<int>(p.ageStage));
    h.mixInt(static_cast<int>(p.generationLod));
    h.mixInt(static_cast<int>(p.season));

    // Crown/attractor distribution.
    h.mixInt(static_cast<int>(p.crownShape));
    h.mixInt(static_cast<int>(p.crownDistribution));
    h.mixFloat(p.crownCenterY);
    h.mixFloat(p.crownRadiusXZ);
    h.mixFloat(p.crownRadiusY);
    h.mixFloat(p.crownFlattenZ);
    h.mixFloat(p.crownShellThickness);
    h.mixVec2(p.crownAsymmetry);
    h.mixFloat(p.crownEnvelopeVariation);
    h.mixFloat(p.crownDensityDistribution);
    h.mixInt(p.attractorCount);
    h.mixInt(p.seed);

    // Growth control (both legacy effective fields and nested mirrors).
    h.mixFloat(p.influenceRadius);
    h.mixFloat(p.killRadius);
    h.mixFloat(p.segmentLength);
    h.mixFloat(p.upwardBias);
    h.mixInt(p.maxIterations);
    h.mixInt(p.maxNodes);
    h.mixGrowth(p.growth);
    h.mixEnvironment(p.environment);
    h.mixBranching(p.branching);

    // Trunk shape, damage and clustering.
    h.mixFloat(p.trunkInitialHeight);
    h.mixFloat(p.trunkCurvature);
    h.mixFloat(p.trunkAsymmetry);
    h.mixFloat(p.trunkBranchingHeight);
    h.mixFloat(p.trunkIrregularity);
    h.mixFloat(p.trunkBaseFlare);
    h.mixFloat(p.trunkFlareHeight);
    h.mixFloat(p.trunkTwist);
    h.mixFloat(p.trunkCrossSectionIrregularity);
    h.mixInt(p.trunkButtressCount);
    h.mixFloat(p.trunkHollowFraction);
    h.mixFloat(p.trunkCavityFraction);
    h.mixFloat(p.trunkKnotTendency);
    h.mixFloat(p.deadBranchFraction);
    h.mixFloat(p.brokenBranchFraction);
    h.mixInt(p.trunkClusteredStems);

    // Roots.
    h.mixBool(p.rootsEnabled);
    h.mixInt(static_cast<int>(p.rootArchitecture));
    h.mixInt(static_cast<int>(p.rootMode));
    h.mixFloat(p.rootDepth);
    h.mixFloat(p.rootSpread);
    h.mixFloat(p.rootDensity);
    h.mixInt(p.rootPrimaryCount);
    h.mixFloat(p.rootSecondaryDensity);
    h.mixFloat(p.rootFineDensity);
    h.mixFloat(p.rootSurfaceExposure);
    h.mixFloat(p.rootButtressFlare);
    h.mixFloat(p.rootButtressHeight);
    h.mixFloat(p.rootRadiusScale);
    h.mixFloat(p.rootTwist);
    h.mixFloat(p.rootDownwardBias);

    // Reproductive feature geometry (colours excluded).
    h.mixBool(p.flowersEnabled);
    h.mixBool(p.fruitsEnabled);
    h.mixInt(static_cast<int>(p.flowerType));
    h.mixInt(static_cast<int>(p.fruitType));
    h.mixFloat(p.flowerSize);
    h.mixFloat(p.fruitSize);
    h.mixFloat(p.flowerDensity);
    h.mixFloat(p.fruitDensity);
    h.mixInt(p.maxFeatures);
    h.mixFloat(p.featureClusterRadius);
    h.mixFloat(p.featureHeightFraction);
    h.mixInt(static_cast<int>(p.flowerSeason));
    h.mixInt(static_cast<int>(p.fruitSeason));
    h.mixBool(p.fruitPersists);
    h.mixInt(p.featureMatureStage);

    // Branch thickness/taper.
    h.mixInt(static_cast<int>(p.taperFunction));
    h.mixFloat(p.rootRadius);
    h.mixFloat(p.taper);
    h.mixFloat(p.taperRate);
    h.mixFloat(p.pipeExponent);
    h.mixFloat(p.minRadius);
    for (float scale : p.branchOrderRadiusScale) h.mixFloat(scale);
    h.mixFloat(p.radiusVariation);

    // Geometry-affecting variation.
    h.mixFloat(p.individualVariation);
    h.mixFloat(p.crownVariation);
    h.mixFloat(p.branchVariation);
    h.mixFloat(p.foliageVariation);
    h.mixFloat(p.variationIntensity);

    // Foliage placement/silhouette/pruning geometry.
    mixGeometryFoliage(h, p.foliage);

    // Stamped geometry resolution.
    h.mixFloat(p.meshMinSize);

    // Nested distribution/noise/mask block.
    const AttractorDistributionParameters& d = p.distributionParams;
    h.mixBool(d.deriveMinimumSeparation);
    h.mixFloat(d.minimumSeparation);
    h.mixInt(d.blueNoiseAttempts);
    h.mixInt(d.stratifiedCells);
    h.mixFloat(d.stratifiedJitter);
    h.mixInt(d.clusterCount);
    h.mixFloat(d.clusterRadius);
    h.mixFloat(d.clusterDensity);
    h.mixFloat(d.clusterVariation);
    h.mixFloat(d.hybridVolume);
    h.mixFloat(d.hybridShell);
    h.mixFloat(d.hybridUniformRandom);
    h.mixFloat(d.hybridBlueNoise);
    h.mixFloat(d.hybridStratified);
    h.mixFloat(d.hybridPerlin);
    h.mixFloat(d.hybridFbm);
    h.mixFloat(d.hybridClustered);
    h.mixBool(d.densityModulationEnabled);
    h.mixNoise(d.densityNoise);
    h.mixFloat(d.densityNormalizationStrength);
    h.mixBool(d.normalizeDensity);
    h.mixBool(d.targetAcceptedCount);
    h.mixInt(d.targetAccepted);
    h.mixInt(d.candidateBudget);
    h.mixNoise(d.displacementNoise);
    h.mixFloat(d.displacementAmplitude);
    h.mixBool(d.independentDisplacementChannels);
    h.mixFloat(d.secondaryDisplacementFrequency);
    h.mixMask(d.mask);
    return TreeGenerationConfig{h.hash};
}

TreeGenerationConfig treeMaterialConfig(const TreeParameters& p) {
    Hasher h;
    h.mix(kMaterialConfigDomainTag);
    h.mixUInt(kTreeMaterialConfigRevision);

    // Identity/presentation context and six-slot semantic identity.
    h.mixInt(static_cast<int>(p.species));
    h.mixInt(static_cast<int>(p.ageStage));
    h.mixInt(static_cast<int>(p.season));
    mixBinding(h, p.materials);

    // Legacy bark identity and appearance.
    h.mixInt(static_cast<int>(p.barkType));
    h.mixFloat(p.barkRoughness);
    h.mixFloat(p.barkFissureDepth);
    h.mixFloat(p.barkFissureFrequency);
    h.mixFloat(p.barkCorkThickness);
    h.mixFloat(p.barkPeeling);
    h.mixFloat(p.barkPlateScale);
    h.mixVec3(p.barkPrimaryColor);
    h.mixVec3(p.barkSecondaryColor);
    h.mixInt(p.barkMaterialBase);

    // Foliage material index, palette, wind response, bump and leaf metadata.
    mixMaterialFoliage(h, p.foliage);

    // Feature presentation and activation (dual geometry/material fields are
    // intentionally also present in treeGeometryConfig).
    h.mixBool(p.flowersEnabled);
    h.mixBool(p.fruitsEnabled);
    h.mixInt(static_cast<int>(p.flowerType));
    h.mixInt(static_cast<int>(p.fruitType));
    h.mixVec3(p.flowerColor);
    h.mixVec3(p.fruitColor);
    h.mixFloat(p.flowerSize);
    h.mixFloat(p.fruitSize);
    h.mixInt(static_cast<int>(p.flowerSeason));
    h.mixInt(static_cast<int>(p.fruitSeason));
    h.mixBool(p.fruitPersists);

    // Crown light emission.
    h.mixBool(p.emitLight);
    h.mixVec3(p.lightColor);
    h.mixFloat(p.lightIntensity);
    h.mixFloat(p.lightRange);
    h.mixFloat(p.lightGlow);
    return TreeGenerationConfig{h.hash};
}

} // namespace tree
