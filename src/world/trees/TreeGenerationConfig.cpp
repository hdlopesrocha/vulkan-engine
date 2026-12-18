#include "src/world/trees/TreeGenerationConfig.hpp"

#include <bit>
#include <cstdint>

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
    }
};

} // namespace

TreeGenerationConfig treeGenerationConfig(const TreeParameters& p) {
    Hasher h;
    h.mixInt(static_cast<int>(p.species));
    h.mixInt(static_cast<int>(p.ageStage));
    h.mixInt(static_cast<int>(p.generationLod));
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

} // namespace tree
