// CPU contract test for Task 24 tree parameter geometry/material/light
// dependency separation: semantic binding, explicit comparisons and
// domain-separated hashes, legacy hash golden compatibility, species preset
// defaults, validator, canonical bridge mapping, bark appearance/morphology
// split, foliage placement invariance and TreeWidget material preview refresh.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include <tuple>
#include <vector>

#include "src/world/botanical/BotanicalBarkCatalog.hpp"
#include "src/world/botanical/BotanicalBarkMaterial.hpp"
#include "src/world/botanical/BotanicalMaterialCatalog.hpp"
#include "src/world/botanical/BotanicalPlant.hpp"
#include "src/world/botanical/BotanicalPlantBridge.hpp"
#include "src/world/botanical/BotanicalSpeciesCatalog.hpp"
#include "src/world/botanical/BotanicalSpeciesDefinition.hpp"
#include "src/world/trees/TreeGenerationConfig.hpp"
#include "src/world/trees/TreeGenerator.hpp"
#include "src/world/trees/TreeParameters.hpp"
#include "src/world/trees/TreeParametersValidator.hpp"
#include "src/world/trees/TreePresets.hpp"
#include "src/world/trees/species/TreeSpeciesPresets.hpp"
#include "src/world/trees/species/TreeSpeciesRegistry.hpp"
#include "src/ui/widgets/TreeWidget.hpp"

namespace {

int g_checks = 0;
int g_failures = 0;

void check(bool condition, const std::string& what) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}

struct Mutation {
    std::string name;
    std::function<void(tree::TreeParameters&)> apply;
    bool dualMaterial = false;
};

template <typename Enum>
Enum nextEnum(Enum value) {
    return static_cast<Enum>((static_cast<int>(value) + 1) % static_cast<int>(Enum::Count));
}

std::vector<Mutation> geometryMutations() {
    std::vector<Mutation> m;
    auto add = [&](std::string name, auto fn, bool dual = false) {
        m.push_back(Mutation{std::move(name), std::move(fn), dual});
    };
    auto addNoise = [&](const std::string& prefix, auto noiseOf) {
        auto addN = [&](const char* field, auto fn) {
            add(prefix + "." + field, [noiseOf, fn](tree::TreeParameters& q) {
                fn(noiseOf(q));
            });
        };
        addN("type", [](auto& n) { n.type = nextEnum(n.type); });
        addN("frequency", [](auto& n) { n.frequency += 0.07f; });
        addN("amplitude", [](auto& n) { n.amplitude += 0.07f; });
        addN("octaves", [](auto& n) { n.octaves += 1; });
        addN("lacunarity", [](auto& n) { n.lacunarity += 0.07f; });
        addN("persistence", [](auto& n) { n.persistence += 0.07f; });
        addN("bias", [](auto& n) { n.bias += 0.07f; });
        addN("strength", [](auto& n) { n.strength += 0.07f; });
        addN("seed", [](auto& n) { n.seed += 1u; });
        addN("direction.x", [](auto& n) { n.direction.x += 0.07f; });
        addN("direction.y", [](auto& n) { n.direction.y += 0.07f; });
        addN("direction.z", [](auto& n) { n.direction.z += 0.07f; });
        addN("normalize", [](auto& n) { n.normalize = !n.normalize; });
    };

    add("species", [](auto& q) { q.species = tree::TreeSpeciesId::HolmOak; }, true);
    add("ageStage", [](auto& q) { q.ageStage = nextEnum(q.ageStage); }, true);
    add("generationLod", [](auto& q) { q.generationLod = nextEnum(q.generationLod); });
    add("season", [](auto& q) { q.season = nextEnum(q.season); }, true);
    add("crownShape", [](auto& q) { q.crownShape = nextEnum(q.crownShape); });
    add("crownDistribution", [](auto& q) { q.crownDistribution = nextEnum(q.crownDistribution); });
    add("distributionParams.deriveMinimumSeparation", [](auto& q) { q.distributionParams.deriveMinimumSeparation = !q.distributionParams.deriveMinimumSeparation; });
    add("distributionParams.minimumSeparation", [](auto& q) { q.distributionParams.minimumSeparation += 0.01f; });
    add("distributionParams.blueNoiseAttempts", [](auto& q) { q.distributionParams.blueNoiseAttempts += 1; });
    add("distributionParams.stratifiedCells", [](auto& q) { q.distributionParams.stratifiedCells += 1; });
    add("distributionParams.stratifiedJitter", [](auto& q) { q.distributionParams.stratifiedJitter += 0.03f; });
    add("distributionParams.clusterCount", [](auto& q) { q.distributionParams.clusterCount += 1; });
    add("distributionParams.clusterRadius", [](auto& q) { q.distributionParams.clusterRadius += 0.03f; });
    add("distributionParams.clusterDensity", [](auto& q) { q.distributionParams.clusterDensity += 0.03f; });
    add("distributionParams.clusterVariation", [](auto& q) { q.distributionParams.clusterVariation += 0.03f; });
    add("distributionParams.hybridVolume", [](auto& q) { q.distributionParams.hybridVolume += 0.03f; });
    add("distributionParams.hybridShell", [](auto& q) { q.distributionParams.hybridShell += 0.03f; });
    add("distributionParams.hybridUniformRandom", [](auto& q) { q.distributionParams.hybridUniformRandom += 0.03f; });
    add("distributionParams.hybridBlueNoise", [](auto& q) { q.distributionParams.hybridBlueNoise += 0.03f; });
    add("distributionParams.hybridStratified", [](auto& q) { q.distributionParams.hybridStratified += 0.03f; });
    add("distributionParams.hybridPerlin", [](auto& q) { q.distributionParams.hybridPerlin += 0.03f; });
    add("distributionParams.hybridFbm", [](auto& q) { q.distributionParams.hybridFbm += 0.03f; });
    add("distributionParams.hybridClustered", [](auto& q) { q.distributionParams.hybridClustered += 0.03f; });
    add("distributionParams.densityModulationEnabled", [](auto& q) { q.distributionParams.densityModulationEnabled = !q.distributionParams.densityModulationEnabled; });
    addNoise("distributionParams.densityNoise", [](auto& q) -> tree::TreeNoiseParameters& { return q.distributionParams.densityNoise; });
    add("distributionParams.densityNormalizationStrength", [](auto& q) { q.distributionParams.densityNormalizationStrength += 0.03f; });
    add("distributionParams.normalizeDensity", [](auto& q) { q.distributionParams.normalizeDensity = !q.distributionParams.normalizeDensity; });
    add("distributionParams.targetAcceptedCount", [](auto& q) { q.distributionParams.targetAcceptedCount = !q.distributionParams.targetAcceptedCount; });
    add("distributionParams.targetAccepted", [](auto& q) { q.distributionParams.targetAccepted += 1; });
    add("distributionParams.candidateBudget", [](auto& q) { q.distributionParams.candidateBudget += 1; });
    addNoise("distributionParams.displacementNoise", [](auto& q) -> tree::TreeNoiseParameters& { return q.distributionParams.displacementNoise; });
    add("distributionParams.displacementAmplitude", [](auto& q) { q.distributionParams.displacementAmplitude += 0.03f; });
    add("distributionParams.independentDisplacementChannels", [](auto& q) { q.distributionParams.independentDisplacementChannels = !q.distributionParams.independentDisplacementChannels; });
    add("distributionParams.secondaryDisplacementFrequency", [](auto& q) { q.distributionParams.secondaryDisplacementFrequency += 0.03f; });
    {
        auto addMask = [&](const char* field, auto fn) {
            add(std::string("distributionParams.mask.") + field,
                [fn](tree::TreeParameters& q) { fn(q.distributionParams.mask); });
        };
        addMask("useCrownEnvelope", [](auto& v) { v.useCrownEnvelope = !v.useCrownEnvelope; });
        addMask("surfaceOnly", [](auto& v) { v.surfaceOnly = !v.surfaceOnly; });
        addMask("surfaceThreshold", [](auto& v) { v.surfaceThreshold += 0.03f; });
        addMask("useHeight", [](auto& v) { v.useHeight = !v.useHeight; });
        addMask("minHeight", [](auto& v) { v.minHeight += 0.03f; });
        addMask("maxHeight", [](auto& v) { v.maxHeight += 0.03f; });
        addMask("useHorizontal", [](auto& v) { v.useHorizontal = !v.useHorizontal; });
        addMask("minRadius", [](auto& v) { v.minRadius += 0.03f; });
        addMask("maxRadius", [](auto& v) { v.maxRadius += 0.03f; });
        addMask("useDirection", [](auto& v) { v.useDirection = !v.useDirection; });
        addMask("direction.x", [](auto& v) { v.direction.x += 0.03f; });
        addMask("direction.y", [](auto& v) { v.direction.y += 0.03f; });
        addMask("direction.z", [](auto& v) { v.direction.z += 0.03f; });
        addMask("minDirectionCos", [](auto& v) { v.minDirectionCos += 0.03f; });
        addMask("useLight", [](auto& v) { v.useLight = !v.useLight; });
        addMask("minLight", [](auto& v) { v.minLight += 0.03f; });
        addMask("useEnvironment", [](auto& v) { v.useEnvironment = !v.useEnvironment; });
        addMask("minMoisture", [](auto& v) { v.minMoisture += 0.03f; });
        addMask("minSoil", [](auto& v) { v.minSoil += 0.03f; });
        addMask("useProcedural", [](auto& v) { v.useProcedural = !v.useProcedural; });
        addMask("proceduralNoise.type", [](auto& v) { v.proceduralNoise.type = nextEnum(v.proceduralNoise.type); });
        addMask("proceduralNoise.frequency", [](auto& v) { v.proceduralNoise.frequency += 0.03f; });
        addMask("proceduralNoise.amplitude", [](auto& v) { v.proceduralNoise.amplitude += 0.03f; });
        addMask("proceduralNoise.octaves", [](auto& v) { v.proceduralNoise.octaves += 1; });
        addMask("proceduralNoise.lacunarity", [](auto& v) { v.proceduralNoise.lacunarity += 0.03f; });
        addMask("proceduralNoise.persistence", [](auto& v) { v.proceduralNoise.persistence += 0.03f; });
        addMask("proceduralNoise.bias", [](auto& v) { v.proceduralNoise.bias += 0.03f; });
        addMask("proceduralNoise.strength", [](auto& v) { v.proceduralNoise.strength += 0.03f; });
        addMask("proceduralNoise.seed", [](auto& v) { v.proceduralNoise.seed += 1u; });
        addMask("proceduralNoise.direction.x", [](auto& v) { v.proceduralNoise.direction.x += 0.03f; });
        addMask("proceduralNoise.direction.y", [](auto& v) { v.proceduralNoise.direction.y += 0.03f; });
        addMask("proceduralNoise.direction.z", [](auto& v) { v.proceduralNoise.direction.z += 0.03f; });
        addMask("proceduralNoise.normalize", [](auto& v) { v.proceduralNoise.normalize = !v.proceduralNoise.normalize; });
        addMask("proceduralThreshold", [](auto& v) { v.proceduralThreshold += 0.03f; });
        addMask("invertProcedural", [](auto& v) { v.invertProcedural = !v.invertProcedural; });
    }
    add("crownCenterY", [](auto& q) { q.crownCenterY += 0.02f; });
    add("crownRadiusXZ", [](auto& q) { q.crownRadiusXZ += 0.02f; });
    add("crownRadiusY", [](auto& q) { q.crownRadiusY += 0.02f; });
    add("crownFlattenZ", [](auto& q) { q.crownFlattenZ += 0.02f; });
    add("crownShellThickness", [](auto& q) { q.crownShellThickness += 0.02f; });
    add("crownAsymmetry.x", [](auto& q) { q.crownAsymmetry.x += 0.02f; });
    add("crownAsymmetry.y", [](auto& q) { q.crownAsymmetry.y += 0.02f; });
    add("crownEnvelopeVariation", [](auto& q) { q.crownEnvelopeVariation += 0.02f; });
    add("crownDensityDistribution", [](auto& q) { q.crownDensityDistribution += 0.02f; });
    add("attractorCount", [](auto& q) { q.attractorCount += 1; });
    add("seed", [](auto& q) { q.seed += 1; });
    add("influenceRadius", [](auto& q) { q.influenceRadius += 0.01f; });
    add("killRadius", [](auto& q) { q.killRadius += 0.01f; });
    add("segmentLength", [](auto& q) { q.segmentLength += 0.01f; });
    add("upwardBias", [](auto& q) { q.upwardBias += 0.01f; });
    add("maxIterations", [](auto& q) { q.maxIterations += 1; });
    add("maxNodes", [](auto& q) { q.maxNodes += 1; });
    add("growth.strategy", [](auto& q) { q.growth.strategy = nextEnum(q.growth.strategy); });
    add("growth.influenceRadius", [](auto& q) { q.growth.influenceRadius += 0.01f; });
    add("growth.killRadius", [](auto& q) { q.growth.killRadius += 0.01f; });
    add("growth.segmentLength", [](auto& q) { q.growth.segmentLength += 0.01f; });
    add("growth.upwardBias", [](auto& q) { q.growth.upwardBias += 0.01f; });
    add("growth.direction.x", [](auto& q) { q.growth.direction.x += 0.02f; });
    add("growth.direction.y", [](auto& q) { q.growth.direction.y += 0.02f; });
    add("growth.direction.z", [](auto& q) { q.growth.direction.z += 0.02f; });
    add("growth.speciesDirection.x", [](auto& q) { q.growth.speciesDirection.x += 0.02f; });
    add("growth.speciesDirection.y", [](auto& q) { q.growth.speciesDirection.y += 0.02f; });
    add("growth.speciesDirection.z", [](auto& q) { q.growth.speciesDirection.z += 0.02f; });
    add("growth.attractorWeight", [](auto& q) { q.growth.attractorWeight += 0.02f; });
    add("growth.directionalWeight", [](auto& q) { q.growth.directionalWeight += 0.02f; });
    add("growth.speciesDirectionWeight", [](auto& q) { q.growth.speciesDirectionWeight += 0.02f; });
    add("growth.gravity", [](auto& q) { q.growth.gravity += 0.02f; });
    add("growth.phototropism", [](auto& q) { q.growth.phototropism += 0.02f; });
    add("growth.competitionWeight", [](auto& q) { q.growth.competitionWeight += 0.02f; });
    add("growth.environmentalSensitivity", [](auto& q) { q.growth.environmentalSensitivity += 0.02f; });
    add("environment.enabled", [](auto& q) { q.environment.enabled = !q.environment.enabled; });
    add("environment.lightDirection.x", [](auto& q) { q.environment.lightDirection.x += 0.02f; });
    add("environment.lightDirection.y", [](auto& q) { q.environment.lightDirection.y += 0.02f; });
    add("environment.lightDirection.z", [](auto& q) { q.environment.lightDirection.z += 0.02f; });
    add("environment.lightIntensity", [](auto& q) { q.environment.lightIntensity += 0.02f; });
    add("environment.lightVariation", [](auto& q) { q.environment.lightVariation += 0.02f; });
    add("environment.lightSeed", [](auto& q) { q.environment.lightSeed += 0.02f; });
    add("environment.windDirection.x", [](auto& q) { q.environment.windDirection.x += 0.02f; });
    add("environment.windDirection.y", [](auto& q) { q.environment.windDirection.y += 0.02f; });
    add("environment.windDirection.z", [](auto& q) { q.environment.windDirection.z += 0.02f; });
    add("environment.windIntensity", [](auto& q) { q.environment.windIntensity += 0.02f; });
    add("environment.windVariation", [](auto& q) { q.environment.windVariation += 0.02f; });
    add("environment.moisture", [](auto& q) { q.environment.moisture += 0.02f; });
    add("environment.soilQuality", [](auto& q) { q.environment.soilQuality += 0.02f; });
    add("environment.availableSpace", [](auto& q) { q.environment.availableSpace += 0.02f; });
    add("environment.neighbourDensity", [](auto& q) { q.environment.neighbourDensity += 0.02f; });
    add("environment.terrainNormal.x", [](auto& q) { q.environment.terrainNormal.x += 0.02f; });
    add("environment.terrainNormal.y", [](auto& q) { q.environment.terrainNormal.y += 0.02f; });
    add("environment.terrainNormal.z", [](auto& q) { q.environment.terrainNormal.z += 0.02f; });
    add("branching.maxBranchOrder", [](auto& q) { q.branching.maxBranchOrder += 1; });
    add("branching.branchingFrequency", [](auto& q) { q.branching.branchingFrequency += 0.02f; });
    add("branching.branchAngleDeg", [](auto& q) { q.branching.branchAngleDeg += 0.5f; });
    add("branching.branchAngleVariationDeg", [](auto& q) { q.branching.branchAngleVariationDeg += 0.5f; });
    add("branching.branchCurvature", [](auto& q) { q.branching.branchCurvature += 0.02f; });
    add("branching.branchLengthScale", [](auto& q) { q.branching.branchLengthScale += 0.02f; });
    add("branching.branchLengthVariation", [](auto& q) { q.branching.branchLengthVariation += 0.02f; });
    add("branching.apicalDominance", [](auto& q) { q.branching.apicalDominance += 0.02f; });
    add("branching.lateralBranching", [](auto& q) { q.branching.lateralBranching += 0.02f; });
    add("branching.orderDistributionBias", [](auto& q) { q.branching.orderDistributionBias += 0.02f; });
    add("branching.splitProbability", [](auto& q) { q.branching.splitProbability += 0.02f; });
    add("trunkInitialHeight", [](auto& q) { q.trunkInitialHeight += 0.02f; });
    add("trunkCurvature", [](auto& q) { q.trunkCurvature += 0.02f; });
    add("trunkAsymmetry", [](auto& q) { q.trunkAsymmetry += 0.02f; });
    add("trunkBranchingHeight", [](auto& q) { q.trunkBranchingHeight += 0.02f; });
    add("trunkIrregularity", [](auto& q) { q.trunkIrregularity += 0.02f; });
    add("trunkBaseFlare", [](auto& q) { q.trunkBaseFlare += 0.02f; });
    add("trunkFlareHeight", [](auto& q) { q.trunkFlareHeight += 0.02f; });
    add("trunkTwist", [](auto& q) { q.trunkTwist += 0.02f; });
    add("trunkCrossSectionIrregularity", [](auto& q) { q.trunkCrossSectionIrregularity += 0.02f; });
    add("trunkButtressCount", [](auto& q) { q.trunkButtressCount += 1; });
    add("trunkHollowFraction", [](auto& q) { q.trunkHollowFraction += 0.02f; });
    add("trunkCavityFraction", [](auto& q) { q.trunkCavityFraction += 0.02f; });
    add("trunkKnotTendency", [](auto& q) { q.trunkKnotTendency += 0.02f; });
    add("deadBranchFraction", [](auto& q) { q.deadBranchFraction += 0.02f; });
    add("brokenBranchFraction", [](auto& q) { q.brokenBranchFraction += 0.02f; });
    add("trunkClusteredStems", [](auto& q) { q.trunkClusteredStems += 1; });
    add("rootsEnabled", [](auto& q) { q.rootsEnabled = !q.rootsEnabled; });
    add("rootArchitecture", [](auto& q) { q.rootArchitecture = nextEnum(q.rootArchitecture); });
    add("rootMode", [](auto& q) { q.rootMode = nextEnum(q.rootMode); });
    add("rootDepth", [](auto& q) { q.rootDepth += 0.02f; });
    add("rootSpread", [](auto& q) { q.rootSpread += 0.02f; });
    add("rootDensity", [](auto& q) { q.rootDensity += 0.02f; });
    add("rootPrimaryCount", [](auto& q) { q.rootPrimaryCount += 1; });
    add("rootSecondaryDensity", [](auto& q) { q.rootSecondaryDensity += 0.02f; });
    add("rootFineDensity", [](auto& q) { q.rootFineDensity += 0.02f; });
    add("rootSurfaceExposure", [](auto& q) { q.rootSurfaceExposure += 0.02f; });
    add("rootButtressFlare", [](auto& q) { q.rootButtressFlare += 0.02f; });
    add("rootButtressHeight", [](auto& q) { q.rootButtressHeight += 0.02f; });
    add("rootRadiusScale", [](auto& q) { q.rootRadiusScale += 0.02f; });
    add("rootTwist", [](auto& q) { q.rootTwist += 0.02f; });
    add("rootDownwardBias", [](auto& q) { q.rootDownwardBias += 0.02f; });
    add("flowersEnabled", [](auto& q) { q.flowersEnabled = !q.flowersEnabled; }, true);
    add("fruitsEnabled", [](auto& q) { q.fruitsEnabled = !q.fruitsEnabled; }, true);
    add("flowerType", [](auto& q) { q.flowerType = nextEnum(q.flowerType); }, true);
    add("fruitType", [](auto& q) { q.fruitType = nextEnum(q.fruitType); }, true);
    add("flowerSize", [](auto& q) { q.flowerSize += 0.03f; }, true);
    add("fruitSize", [](auto& q) { q.fruitSize += 0.03f; }, true);
    add("flowerDensity", [](auto& q) { q.flowerDensity += 0.03f; });
    add("fruitDensity", [](auto& q) { q.fruitDensity += 0.03f; });
    add("maxFeatures", [](auto& q) { q.maxFeatures += 1; });
    add("featureClusterRadius", [](auto& q) { q.featureClusterRadius += 0.03f; });
    add("featureHeightFraction", [](auto& q) { q.featureHeightFraction += 0.03f; });
    add("flowerSeason", [](auto& q) { q.flowerSeason = nextEnum(q.flowerSeason); }, true);
    add("fruitSeason", [](auto& q) { q.fruitSeason = nextEnum(q.fruitSeason); }, true);
    add("fruitPersists", [](auto& q) { q.fruitPersists = !q.fruitPersists; }, true);
    add("featureMatureStage", [](auto& q) { q.featureMatureStage += 1; });
    add("taperFunction", [](auto& q) { q.taperFunction = nextEnum(q.taperFunction); });
    add("rootRadius", [](auto& q) { q.rootRadius += 0.01f; });
    add("taper", [](auto& q) { q.taper += 0.01f; });
    add("taperRate", [](auto& q) { q.taperRate += 0.01f; });
    add("pipeExponent", [](auto& q) { q.pipeExponent += 0.02f; });
    add("minRadius", [](auto& q) { q.minRadius += 0.01f; });
    for (std::size_t i = 0; i < 8; ++i) {
        add("branchOrderRadiusScale[" + std::to_string(i) + "]",
            [i](auto& q) { q.branchOrderRadiusScale[i] += 0.03f; });
    }
    add("radiusVariation", [](auto& q) { q.radiusVariation += 0.02f; });
    add("individualVariation", [](auto& q) { q.individualVariation += 0.02f; });
    add("crownVariation", [](auto& q) { q.crownVariation += 0.02f; });
    add("branchVariation", [](auto& q) { q.branchVariation += 0.02f; });
    add("foliageVariation", [](auto& q) { q.foliageVariation += 0.02f; });
    add("variationIntensity", [](auto& q) { q.variationIntensity += 0.02f; });
    add("foliage.enabled", [](auto& q) { q.foliage.enabled = !q.foliage.enabled; });
    add("foliage.density", [](auto& q) { q.foliage.density += 0.03f; });
    add("foliage.minDepthFraction", [](auto& q) { q.foliage.minDepthFraction += 0.03f; });
    add("foliage.minBranchOrder", [](auto& q) { q.foliage.minBranchOrder += 1; });
    add("foliage.size", [](auto& q) { q.foliage.size += 0.01f; });
    add("foliage.sizeJitter", [](auto& q) { q.foliage.sizeJitter += 0.03f; });
    add("foliage.lengthScale", [](auto& q) { q.foliage.lengthScale += 0.03f; });
    add("foliage.widthScale", [](auto& q) { q.foliage.widthScale += 0.03f; });
    add("foliage.thickness", [](auto& q) { q.foliage.thickness += 0.03f; });
    add("foliage.outwardOffset", [](auto& q) { q.foliage.outwardOffset += 0.03f; });
    add("foliage.surfaceOnly", [](auto& q) { q.foliage.surfaceOnly = !q.foliage.surfaceOnly; });
    add("foliage.surfaceThreshold", [](auto& q) { q.foliage.surfaceThreshold += 0.03f; });
    add("foliage.maxClusters", [](auto& q) { q.foliage.maxClusters += 1; });
    add("foliage.seed", [](auto& q) { q.foliage.seed += 1; });
    add("foliage.architecture", [](auto& q) { q.foliage.architecture = nextEnum(q.foliage.architecture); });
    add("foliage.distribution", [](auto& q) { q.foliage.distribution = nextEnum(q.foliage.distribution); });
    add("foliage.whorlCount", [](auto& q) { q.foliage.whorlCount += 1; });
    add("foliage.whorlSpacing", [](auto& q) { q.foliage.whorlSpacing += 0.03f; });
    add("foliage.alongBranchSpacing", [](auto& q) { q.foliage.alongBranchSpacing += 0.03f; });
    add("foliage.clusterRadius", [](auto& q) { q.foliage.clusterRadius += 0.03f; });
    add("foliage.clusterGroupCount", [](auto& q) { q.foliage.clusterGroupCount += 1; });
    add("foliage.orientationVariation", [](auto& q) { q.foliage.orientationVariation += 0.03f; });
    add("foliage.droop", [](auto& q) { q.foliage.droop += 0.03f; });
    add("foliage.seasonalDrop", [](auto& q) { q.foliage.seasonalDrop += 0.03f; });
    add("foliage.shape", [](auto& q) { q.foliage.shape = nextEnum(q.foliage.shape); });
    add("foliage.innerDensity", [](auto& q) { q.foliage.innerDensity += 0.03f; });
    add("foliage.outerDensity", [](auto& q) { q.foliage.outerDensity += 0.03f; });
    add("foliage.sunDensity", [](auto& q) { q.foliage.sunDensity += 0.03f; });
    add("foliage.shadowDensity", [](auto& q) { q.foliage.shadowDensity += 0.03f; });
    add("foliage.orientationTilt", [](auto& q) { q.foliage.orientationTilt += 0.03f; });
    add("foliage.clusterOverlap", [](auto& q) { q.foliage.clusterOverlap += 0.03f; });
    add("foliage.springDensityScale", [](auto& q) { q.foliage.springDensityScale += 0.03f; });
    add("foliage.autumnDensityScale", [](auto& q) { q.foliage.autumnDensityScale += 0.03f; });
    add("foliage.winterDensityScale", [](auto& q) { q.foliage.winterDensityScale += 0.03f; });
    add("foliage.evergreen", [](auto& q) { q.foliage.evergreen = !q.foliage.evergreen; });
    add("meshMinSize", [](auto& q) { q.meshMinSize += 0.05f; });
    return m;
}

std::vector<Mutation> materialMutations() {
    std::vector<Mutation> m;
    auto add = [&](std::string name, auto fn, bool isLight = false) {
        Mutation mut{std::move(name), std::move(fn), false};
        // isLight is encoded by name prefix via lambda; handled by caller tests.
        if (isLight) mut.dualMaterial = true; // reused locally as light flag in material tests
        m.push_back(std::move(mut));
    };
    add("materials.trunkBark", [](auto& q) { q.materials.trunkBark = "bark.quercus-ilex"; });
    add("materials.branchBark", [](auto& q) { q.materials.branchBark = "bark.quercus-ilex"; });
    add("materials.rootBark", [](auto& q) { q.materials.rootBark = "root-bark.quercus-ilex"; });
    add("materials.exposedRoot", [](auto& q) { q.materials.exposedRoot = "wood.quercus-ilex"; });
    add("materials.deadwood", [](auto& q) { q.materials.deadwood = "wood.quercus-ilex"; });
    add("materials.detailWood", [](auto& q) { q.materials.detailWood = "wood.quercus-ilex"; });
    add("barkType", [](auto& q) { q.barkType = nextEnum(q.barkType); });
    add("barkRoughness", [](auto& q) { q.barkRoughness += 0.03f; });
    add("barkFissureDepth", [](auto& q) { q.barkFissureDepth += 0.03f; });
    add("barkFissureFrequency", [](auto& q) { q.barkFissureFrequency += 0.3f; });
    add("barkCorkThickness", [](auto& q) { q.barkCorkThickness += 0.03f; });
    add("barkPeeling", [](auto& q) { q.barkPeeling += 0.03f; });
    add("barkPlateScale", [](auto& q) { q.barkPlateScale += 0.03f; });
    add("barkPrimaryColor.x", [](auto& q) { q.barkPrimaryColor.x += 0.03f; });
    add("barkPrimaryColor.y", [](auto& q) { q.barkPrimaryColor.y += 0.03f; });
    add("barkPrimaryColor.z", [](auto& q) { q.barkPrimaryColor.z += 0.03f; });
    add("barkSecondaryColor.x", [](auto& q) { q.barkSecondaryColor.x += 0.03f; });
    add("barkSecondaryColor.y", [](auto& q) { q.barkSecondaryColor.y += 0.03f; });
    add("barkSecondaryColor.z", [](auto& q) { q.barkSecondaryColor.z += 0.03f; });
    add("barkMaterialBase", [](auto& q) { q.barkMaterialBase += 1; });
    add("foliage.materialIndex", [](auto& q) { q.foliage.materialIndex += 1; });
    add("foliage.windResponse", [](auto& q) { q.foliage.windResponse += 0.05f; });
    add("foliage.autumnColor.x", [](auto& q) { q.foliage.autumnColor.x += 0.03f; });
    add("foliage.autumnColor.y", [](auto& q) { q.foliage.autumnColor.y += 0.03f; });
    add("foliage.autumnColor.z", [](auto& q) { q.foliage.autumnColor.z += 0.03f; });
    add("foliage.autumnMix", [](auto& q) { q.foliage.autumnMix += 0.03f; });
    add("foliage.bump", [](auto& q) { q.foliage.bump = nextEnum(q.foliage.bump); });
    add("foliage.bumpFrequency", [](auto& q) { q.foliage.bumpFrequency += 0.03f; });
    add("foliage.bumpAmplitude", [](auto& q) { q.foliage.bumpAmplitude += 0.03f; });
    add("foliage.bumpRotationDeg", [](auto& q) { q.foliage.bumpRotationDeg += 0.03f; });
    auto addVec3 = [&](const char* name, auto vecOf) {
        for (const char* axis : {"x", "y", "z"}) {
            std::string field = std::string(name) + "." + axis;
            add(field, [vecOf, axis](tree::TreeParameters& q) {
                glm::vec3& v = vecOf(q);
                if (axis[0] == 'x') v.x += 0.03f;
                else if (axis[0] == 'y') v.y += 0.03f;
                else v.z += 0.03f;
            });
        }
    };
    addVec3("foliage.primaryColor", [](auto& q) -> glm::vec3& { return q.foliage.primaryColor; });
    addVec3("foliage.secondaryColor", [](auto& q) -> glm::vec3& { return q.foliage.secondaryColor; });
    add("foliage.colorNoiseFrequency", [](auto& q) { q.foliage.colorNoiseFrequency += 0.03f; });
    add("foliage.colorVariation", [](auto& q) { q.foliage.colorVariation += 0.03f; });
    add("foliage.marginSerration", [](auto& q) { q.foliage.marginSerration += 0.03f; });
    add("foliage.tipPointedness", [](auto& q) { q.foliage.tipPointedness += 0.03f; });
    add("foliage.leafCurvature", [](auto& q) { q.foliage.leafCurvature += 0.03f; });
    add("foliage.midribDepth", [](auto& q) { q.foliage.midribDepth += 0.03f; });
    add("foliage.veinDensity", [](auto& q) { q.foliage.veinDensity += 0.03f; });
    add("foliage.compoundLeaflets", [](auto& q) { q.foliage.compoundLeaflets += 1; });
    add("foliage.leafAttachAngleDeg", [](auto& q) { q.foliage.leafAttachAngleDeg += 0.3f; });
    addVec3("foliage.youngColor", [](auto& q) -> glm::vec3& { return q.foliage.youngColor; });
    addVec3("foliage.oldColor", [](auto& q) -> glm::vec3& { return q.foliage.oldColor; });
    addVec3("foliage.sunColor", [](auto& q) -> glm::vec3& { return q.foliage.sunColor; });
    addVec3("foliage.shadowColor", [](auto& q) -> glm::vec3& { return q.foliage.shadowColor; });
    addVec3("foliage.springColor", [](auto& q) -> glm::vec3& { return q.foliage.springColor; });
    addVec3("foliage.winterColor", [](auto& q) -> glm::vec3& { return q.foliage.winterColor; });
    add("flowerColor.x", [](auto& q) { q.flowerColor.x += 0.03f; });
    add("flowerColor.y", [](auto& q) { q.flowerColor.y += 0.03f; });
    add("flowerColor.z", [](auto& q) { q.flowerColor.z += 0.03f; });
    add("fruitColor.x", [](auto& q) { q.fruitColor.x += 0.03f; });
    add("fruitColor.y", [](auto& q) { q.fruitColor.y += 0.03f; });
    add("fruitColor.z", [](auto& q) { q.fruitColor.z += 0.03f; });
    add("emitLight", [](auto& q) { q.emitLight = !q.emitLight; }, true);
    add("lightColor.x", [](auto& q) { q.lightColor.x += 0.03f; }, true);
    add("lightColor.y", [](auto& q) { q.lightColor.y += 0.03f; }, true);
    add("lightColor.z", [](auto& q) { q.lightColor.z += 0.03f; }, true);
    add("lightIntensity", [](auto& q) { q.lightIntensity += 5.0f; }, true);
    add("lightRange", [](auto& q) { q.lightRange += 5.0f; }, true);
    add("lightGlow", [](auto& q) { q.lightGlow += 0.1f; }, true);
    return m;
}

std::uint64_t mix64(std::uint64_t h, std::uint64_t v) {
    h ^= v + 0x9e3779b97f4a7c15ull + (h << 6u) + (h >> 2u);
    return h;
}

std::string bindingSlot(const ::BotanicalMaterialBinding& b, int slot) {
    switch (slot) {
        case 0: return b.trunkBark;
        case 1: return b.branchBark;
        case 2: return b.rootBark;
        case 3: return b.exposedRoot;
        case 4: return b.deadwood;
        default: return b.detailWood;
    }
}


void testDefaultBindingAndValidation() {
    tree::TreeParameters defaults;
    check(defaults.materials.empty(), "TreeParameters default binding is empty");
    check(defaults.materials.trunkBark.empty() && defaults.materials.branchBark.empty() &&
              defaults.materials.rootBark.empty() && defaults.materials.exposedRoot.empty() &&
              defaults.materials.deadwood.empty() && defaults.materials.detailWood.empty(),
          "all six default binding slots are empty");
    check(defaults == tree::TreeParameters{}, "default TreeParameters equality");
    check(BotanicalMaterialCatalog::validateBinding(defaults.materials),
          "empty legacy binding validates");
    check(tree::TreeParametersValidator::validate(defaults),
          "validator accepts empty legacy binding");

    tree::TreeParameters base = tree::treeSpeciesParameters(
        tree::TreeSpeciesId::CorkOak, tree::TreeAgeStage::Mature, 42);
    check(!base.materials.empty(), "species preset populates binding");
    check(base.materials == BotanicalMaterialCatalog::defaultBinding(tree::TreeSpeciesId::CorkOak),
          "CorkOak preset uses deterministic catalog default binding");
    for (int slot = 0; slot < 6; ++slot) {
        check(!bindingSlot(base.materials, slot).empty(),
              "default binding slot populated: " + std::to_string(slot));
    }

    ::BotanicalMaterialBinding valid = base.materials;
    std::string error;
    check(BotanicalMaterialCatalog::validateBinding(valid, &error),
          "valid binding accepted: " + error);
    ::BotanicalMaterialBinding partial = valid;
    partial.branchBark.clear();
    check(!BotanicalMaterialCatalog::validateBinding(partial, &error),
          "partial binding rejected");
    ::BotanicalMaterialBinding wrongOrgan = valid;
    wrongOrgan.trunkBark = "wood.quercus-suber";
    check(!BotanicalMaterialCatalog::validateBinding(wrongOrgan, &error),
          "wrong organ prefix rejected");
    ::BotanicalMaterialBinding malformed = valid;
    malformed.branchBark = "bark.Quercus-Suber";
    check(!BotanicalMaterialCatalog::validateBinding(malformed, &error),
          "malformed grammar rejected");
    ::BotanicalMaterialBinding unknownSpecies = valid;
    unknownSpecies.deadwood = "wood.not-a-species";
    check(!BotanicalMaterialCatalog::validateBinding(unknownSpecies, &error),
          "unknown species slug rejected");
    ::BotanicalMaterialBinding variant = valid;
    variant.exposedRoot = "wood.quercus-suber.alt";
    check(!BotanicalMaterialCatalog::validateBinding(variant, &error),
          "variant suffix is not canonical binding grammar");

    ::BotanicalMaterialBinding knownUnavailable =
        BotanicalMaterialCatalog::defaultBinding(tree::TreeSpeciesId::Beech);
    check(knownUnavailable.trunkBark == "bark.fagus-sylvatica",
          "Beech default keeps known-unavailable bark identity");
    check(BotanicalMaterialCatalog::validateBinding(knownUnavailable, &error),
          "known-unavailable binding accepted: " + error);
    ::BotanicalMaterialResolution resolution;
    check(BotanicalMaterialCatalog::resolve(knownUnavailable.trunkBark, resolution, &error),
          "known-unavailable identity resolves without error: " + error);
    check(!resolution.available(), "known-unavailable identity reports unavailable");
    tree::TreeParameters unavailableParams = base;
    unavailableParams.materials = knownUnavailable;
    check(tree::TreeParametersValidator::validate(unavailableParams, &error),
          "validator accepts known-unavailable binding: " + error);
    tree::TreeParameters invalidParams = base;
    invalidParams.materials.trunkBark = "bark.Quercus-Suber";
    std::string sanitizeError;
    check(!tree::TreeParametersValidator::sanitize(invalidParams, &sanitizeError),
          "sanitize rejects invalid semantic binding");
    check(invalidParams.materials.trunkBark == "bark.Quercus-Suber",
          "sanitize does not rewrite or normalize semantic keys");
    tree::TreeParameters validParams = base;
    const auto exactBinding = validParams.materials;
    check(tree::TreeParametersValidator::sanitize(validParams, &sanitizeError),
          "sanitize preserves valid binding");
    check(validParams.materials == exactBinding,
          "sanitize does not alter valid binding strings");
}

void testSpeciesDefaultsAndGeometryRegression() {
    std::uint64_t digest = 0x243f6a8885a308d3ull;
    for (std::size_t i = 0; i < static_cast<std::size_t>(tree::TreeSpeciesId::Count); ++i) {
        const auto id = static_cast<tree::TreeSpeciesId>(i);
        const BotanicalMaterialBinding expected = BotanicalMaterialCatalog::defaultBinding(id);
        for (int stage = 0; stage < static_cast<int>(tree::TreeAgeStage::Count); ++stage) {
            const tree::TreeParameters p = tree::treeSpeciesParameters(
                id, static_cast<tree::TreeAgeStage>(stage), 42);
            check(p.species == id, "preset species matches request");
            check(p.ageStage == static_cast<tree::TreeAgeStage>(stage),
                  "preset age stage matches request");
            check(p.materials == expected, "preset binding deterministic for species");
            check(BotanicalMaterialCatalog::validateBinding(p.materials, nullptr),
                  "preset binding validates for every species/age");
            check(tree::TreeParametersValidator::validate(p, nullptr),
                  "preset passes TreeParametersValidator");
            check(tree::treeSpeciesParameters(id, static_cast<tree::TreeAgeStage>(stage), 42)
                      .materials == expected,
                  "preset binding deterministic on repeat");
            digest = mix64(digest, tree::treeGenerationConfig(p).hash);
        }
        const tree::TreeParameters specimen = tree::treeSpecimenParameters(
            id, tree::TreeAgeStage::Mature, 42, tree::TreeSeason::Summer, 1.0f);
        check(specimen.materials == expected,
              "specimen preset receives species default binding");
    }
    check(digest == 0x253da2a4356f9d22ull,
          "all 30 species x 5 age stages preserve pre-Task-24 legacy hash/geometry digest");
    check(tree::treePresetParameters(tree::TreePreset::Generic).materials.empty(),
          "legacy paper/Cork preset keeps empty binding");
    const auto& profile = tree::TreeSpeciesRegistry::profile(tree::TreeSpeciesId::CorkOak);
    tree::TreeParameters applied;
    tree::applyTreeSpeciesProfile(profile, tree::TreeAgeStage::Old, applied);
    check(applied.materials == BotanicalMaterialCatalog::defaultBinding(tree::TreeSpeciesId::CorkOak),
          "applyTreeSpeciesProfile applies default binding");
}

void testComparisonsAndHashes() {
    const tree::TreeParameters base = tree::treeSpeciesParameters(
        tree::TreeSpeciesId::CorkOak, tree::TreeAgeStage::Mature, 42);
    const auto gh0 = tree::treeGeometryConfig(base).hash;
    const auto mh0 = tree::treeMaterialConfig(base).hash;
    const auto legacy0 = tree::treeGenerationConfig(base).hash;
    check(tree::treeGeometryConfig(base).hash == gh0, "geometry hash deterministic");
    check(tree::treeMaterialConfig(base).hash == mh0, "material hash deterministic");
    check(base == base, "default equality reflexive");
    check(base.sameGeometry(base) && base.sameMaterial(base) && base.sameLight(base),
          "all comparison groups true for identical params");

    const auto geometry = geometryMutations();
    check(geometry.size() >= 200, "geometry mutation inventory is exhaustive");
    for (const Mutation& mutation : geometry) {
        tree::TreeParameters q = base;
        mutation.apply(q);
        check(!(q == base), "full operator== detects geometry mutation: " + mutation.name);
        check(!q.sameGeometry(base) && !base.sameGeometry(q),
              "sameGeometry false for geometry mutation: " + mutation.name);
        check(tree::treeGeometryConfig(q).hash != gh0,
              "geometry hash detects geometry mutation: " + mutation.name);
        if (mutation.dualMaterial) {
            check(!q.sameMaterial(base), "dual field changes sameMaterial: " + mutation.name);
            check(tree::treeMaterialConfig(q).hash != mh0,
                  "dual field changes material hash: " + mutation.name);
        } else {
            check(q.sameMaterial(base), "pure geometry mutation preserves sameMaterial: " + mutation.name);
            check(tree::treeMaterialConfig(q).hash == mh0,
                  "pure geometry mutation preserves material hash: " + mutation.name);
        }
        check(q.sameLight(base), "geometry mutation preserves sameLight: " + mutation.name);
    }

    const auto material = materialMutations();
    check(material.size() >= 70, "material mutation inventory is exhaustive");
    for (const Mutation& mutation : material) {
        tree::TreeParameters q = base;
        mutation.apply(q);
        const bool isLight = mutation.dualMaterial;
        check(!(q == base), "full operator== detects material mutation: " + mutation.name);
        check(q.sameGeometry(base) && base.sameGeometry(q),
              "material mutation preserves sameGeometry: " + mutation.name);
        check(tree::treeGeometryConfig(q).hash == gh0,
              "material mutation preserves geometry hash: " + mutation.name);
        check(tree::treeMaterialConfig(q).hash != mh0,
              "material mutation changes material hash: " + mutation.name);
        if (isLight) {
            check(!q.sameLight(base) && !base.sameLight(q),
                  "light mutation changes sameLight: " + mutation.name);
            check(q.sameMaterial(base), "light mutation preserves sameMaterial: " + mutation.name);
        } else {
            check(!q.sameMaterial(base),
                  "material mutation changes sameMaterial: " + mutation.name);
            check(q.sameLight(base), "non-light material mutation preserves sameLight: " + mutation.name);
        }
    }

    // Truth-table dual feature and placement checks.
    {
        tree::TreeParameters q = base;
        q.flowerType = nextEnum(q.flowerType);
        check(!q.sameGeometry(base) && !q.sameMaterial(base),
              "dual feature type changes geometry and material comparisons");
        q = base;
        q.fruitSize += 0.1f;
        check(!q.sameGeometry(base) && !q.sameMaterial(base),
              "dual feature size changes geometry and material comparisons");
        q = base;
        q.flowerColor.x += 0.05f;
        check(q.sameGeometry(base) && !q.sameMaterial(base) &&
                  tree::treeGeometryConfig(q).hash == gh0 &&
                  tree::treeMaterialConfig(q).hash != mh0,
              "feature colour is material-only");
        q = base;
        q.flowerDensity += 0.05f;
        check(!q.sameGeometry(base) && q.sameMaterial(base) &&
                  tree::treeGeometryConfig(q).hash != gh0 &&
                  tree::treeMaterialConfig(q).hash == mh0,
              "feature density is geometry-only");
        q = base;
        q.foliage.density += 0.05f;
        check(!q.sameGeometry(base) && q.sameMaterial(base),
              "foliage density is geometry-only");
        q = base;
        q.foliage.primaryColor.x += 0.05f;
        check(q.sameGeometry(base) && !q.sameMaterial(base) &&
                  tree::treeGeometryConfig(q).hash == gh0 &&
                  tree::treeMaterialConfig(q).hash != mh0,
              "foliage palette is material-only");
        q = base;
        q.emitLight = !q.emitLight;
        check(q.sameGeometry(base) && q.sameMaterial(base) && !q.sameLight(base) &&
                  tree::treeGeometryConfig(q).hash == gh0 &&
                  tree::treeMaterialConfig(q).hash != mh0,
              "light fields have an independent comparison group and material hash");
    }

    // String hashing: slot order, length, byte content and no std::string object memory.
    {
        tree::TreeParameters a = base;
        tree::TreeParameters b = base;
        a.materials.trunkBark = "abc";
        b.materials.trunkBark = "";
        check(tree::treeMaterialConfig(a).hash != tree::treeMaterialConfig(b).hash,
              "empty and non-empty semantic strings hash differently");
        b.materials.trunkBark = "abd";
        check(tree::treeMaterialConfig(a).hash != tree::treeMaterialConfig(b).hash,
              "byte content affects semantic string hash");
        b.materials.trunkBark = "ab";
        check(tree::treeMaterialConfig(a).hash != tree::treeMaterialConfig(b).hash,
              "length prefix affects semantic string hash");
        b.materials.trunkBark = std::string("a\0b", 3);
        tree::TreeParameters c = base;
        c.materials.trunkBark = std::string("a", 1);
        check(tree::treeMaterialConfig(b).hash != tree::treeMaterialConfig(c).hash,
              "embedded NUL byte is hashed by length");
        tree::TreeParameters p1 = base;
        tree::TreeParameters p2 = base;
        tree::TreeParameters p3 = base;
        p1.materials.trunkBark = "bark.quercus-suber";
        p1.materials.branchBark = "bark.quercus-ilex";
        p2.materials.trunkBark = "bark.quercus-ilex";
        p2.materials.branchBark = "bark.quercus-suber";
        check(tree::treeMaterialConfig(p1).hash != tree::treeMaterialConfig(p2).hash,
              "slot order affects material hash");
        p3.materials = p1.materials;
        p3.materials.trunkBark.reserve(200);
        check(tree::treeMaterialConfig(p3).hash == tree::treeMaterialConfig(p1).hash,
              "same semantic strings with different capacity hash identically");
    }

    // Legacy hash compatibility and domain independence.
    tree::TreeParameters legacyChanged = base;
    legacyChanged.materials.trunkBark = "bark.quercus-ilex";
    check(tree::treeGenerationConfig(legacyChanged).hash == legacy0,
          "legacy hash ignores new semantic binding");
    check(tree::treeGeometryConfig(legacyChanged).hash == gh0,
          "geometry hash ignores new semantic binding");
    check(tree::treeMaterialConfig(legacyChanged).hash != mh0,
          "material hash includes new semantic binding");
    check(gh0 != mh0, "geometry and material hashes are domain separated");
}

void testLegacyHashGolden() {
    using namespace tree;
    TreeParameters defaults;
    check(treeGenerationConfig(defaults).hash == 0x9569afef430a3297ull,
          "legacy hash golden: default");
    TreeParameters bark = defaults;
    bark.barkType = BarkType::Cork;
    bark.barkRoughness = 0.81f;
    bark.barkPrimaryColor = glm::vec3(0.41f, 0.32f, 0.21f);
    bark.barkMaterialBase = 27;
    check(treeGenerationConfig(bark).hash == 0xd348868c168e8653ull,
          "legacy hash golden: bark material snapshot");
    TreeParameters foliage = defaults;
    foliage.foliage.materialIndex = 17;
    foliage.foliage.primaryColor = glm::vec3(0.2f, 0.5f, 0.1f);
    foliage.foliage.secondaryColor = glm::vec3(0.6f, 0.7f, 0.2f);
    foliage.foliage.autumnMix = 0.43f;
    foliage.foliage.bump = FoliageBump::Sine;
    foliage.foliage.bumpAmplitude = 0.77f;
    foliage.foliage.windResponse = 0.31f;
    check(treeGenerationConfig(foliage).hash == 0x7db76ccfb750bc2cull,
          "legacy hash golden: foliage snapshot");
    TreeParameters light = defaults;
    light.emitLight = true;
    light.lightColor = glm::vec3(0.2f, 0.4f, 0.6f);
    light.lightIntensity = 123.0f;
    light.lightRange = 456.0f;
    light.lightGlow = 0.7f;
    check(treeGenerationConfig(light).hash == 0xbe000dae0d508c8bull,
          "legacy hash golden: light snapshot");
    TreeParameters species = treeSpeciesParameters(
        TreeSpeciesId::CorkOak, TreeAgeStage::Mature, 42);
    check(treeGenerationConfig(species).hash == 0xbe6afef2c1afce54ull,
          "legacy hash golden: CorkOak mature seed 42");
    TreeParameters speciesAll = species;
    speciesAll.barkType = BarkType::Peeling;
    speciesAll.barkRoughness = 0.12f;
    speciesAll.barkMaterialBase = 9;
    speciesAll.foliage.materialIndex = 2;
    speciesAll.foliage.primaryColor = glm::vec3(0.7f, 0.1f, 0.2f);
    speciesAll.foliage.marginSerration = 0.8f;
    speciesAll.emitLight = true;
    speciesAll.lightIntensity = 777.0f;
    check(treeGenerationConfig(speciesAll).hash == 0x8633c5c4a3b89eb3ull,
          "legacy hash golden: material and light edits");
}

void testBarkAppearanceMorphologySplit() {
    const BotanicalBarkProfile& cork = BotanicalBarkCatalog::profileFor("quercus-suber");
    const BotanicalWoodProfile& wood = BotanicalBarkCatalog::woodFor("quercus-suber");
    tree::TreeParameters base = tree::treeSpeciesParameters(
        tree::TreeSpeciesId::CorkOak, tree::TreeAgeStage::Mature, 42);
    const float twist = base.trunkTwist;
    const float knot = base.trunkKnotTendency;
    tree::TreeParameters appearance = base;
    BotanicalBarkMaterial::applyAppearanceToTreeParameters(cork, wood, appearance);
    check(appearance.barkMaterialBase == cork.materialBase,
          "appearance split updates bark material base");
    check(appearance.barkRoughness == std::clamp(cork.roughness, 0.0f, 1.0f) &&
              appearance.barkFissureDepth == std::clamp(cork.fissureDepth, 0.0f, 1.0f) &&
              appearance.barkCorkThickness == std::clamp(cork.corkThickness, 0.0f, 1.0f),
          "appearance split updates bark material controls");
    check(appearance.trunkTwist == twist && appearance.trunkKnotTendency == knot,
          "appearance split preserves trunk twist and knot geometry");
    check(appearance.rootRadius == base.rootRadius &&
              appearance.rootDepth == base.rootDepth &&
              appearance.crownRadiusXZ == base.crownRadiusXZ &&
              appearance.branching == base.branching &&
              appearance.rootsEnabled == base.rootsEnabled &&
              appearance.foliage == base.foliage &&
              appearance.flowersEnabled == base.flowersEnabled &&
              appearance.fruitsEnabled == base.fruitsEnabled,
          "appearance split leaves non-bark fields unchanged");
    check(appearance.sameGeometry(base) && !appearance.sameMaterial(base),
          "appearance split is geometry-neutral material change");
    check(tree::treeGeometryConfig(appearance).hash ==
              tree::treeGeometryConfig(base).hash,
          "appearance split preserves geometry hash");

    tree::TreeParameters wrapper = base;
    BotanicalBarkMaterial::applyToTreeParameters(cork, wood, wrapper);
    check(wrapper == appearance,
          "applyToTreeParameters remains appearance-only compatibility wrapper");
    check(wrapper.trunkTwist == twist && wrapper.trunkKnotTendency == knot,
          "compatibility wrapper preserves trunk morphology");

    tree::TreeParameters morph = base;
    morph.trunkTwist = 0.9f;
    morph.trunkKnotTendency = 0.8f;
    const float twistBefore = morph.trunkTwist;
    const float knotBefore = morph.trunkKnotTendency;
    BotanicalBarkMaterial::applyMorphologyToTreeParameters(cork, morph);
    check(morph.trunkTwist == twistBefore && morph.trunkKnotTendency == knotBefore,
          "explicit bark morphology never lowers authored values");
    tree::TreeParameters lowMorph;
    lowMorph.trunkTwist = 0.01f;
    lowMorph.trunkKnotTendency = 0.01f;
    BotanicalBarkMaterial::applyMorphologyToTreeParameters(cork, lowMorph);
    check(lowMorph.trunkTwist == std::clamp(std::max(0.01f, cork.twist * 0.5f), 0.0f, 1.5f),
          "explicit bark morphology raises twist with max semantics");
    check(lowMorph.trunkKnotTendency ==
              std::clamp(std::max(0.01f, cork.knotTendency), 0.0f, 1.0f),
          "explicit bark morphology raises knot with max semantics");

    const tree::TreeSpeciesProfile& profile =
        tree::TreeSpeciesRegistry::profile(tree::TreeSpeciesId::Banana);
    tree::TreeParameters banana = tree::treeSpeciesParameters(
        tree::TreeSpeciesId::Banana, tree::TreeAgeStage::Mature, 42);
    tree::TreeParameters explicitMorph = tree::TreeParameters{};
    explicitMorph.trunkTwist = profile.trunk.twist;
    explicitMorph.trunkKnotTendency = profile.trunk.knotTendency;
    BotanicalBarkMaterial::applyMorphologyToTreeParameters(profile.bark, explicitMorph);
    check(explicitMorph.trunkTwist ==
              std::clamp(std::max(profile.trunk.twist, profile.bark.twist * 0.5f), 0.0f, 1.5f),
          "species BarkProfile morphology applies twist max");
    check(explicitMorph.trunkKnotTendency == profile.trunk.knotTendency,
          "species BarkProfile morphology keeps authoritative trunk knot");
    check(banana.trunkTwist >= 0.0f && banana.trunkKnotTendency >= 0.0f,
          "Banana preset remains valid after morphology split");
}

void testBotanicalBridgeMapping() {
    const BotanicalSpeciesDefinition* def =
        BotanicalSpeciesCatalog::findById("quercus-suber");
    check(def != nullptr, "bridge species definition exists");
    if (!def) return;
    BotanicalPlant plant = BotanicalPlant::create(*def, "bridge-mapping", 42u);
    tree::TreeParameters bridged = BotanicalPlantBridge::toTreeParameters(plant, *def);
    const tree::TreeParameters existing = tree::treeSpecimenParameters(
        def->legacySpecies, plant.growthStage, 42, tree::TreeSeason::Summer,
        1.0f);
    check(bridged == existing, "default bridge remains byte-equal to specimen preset");
    check(bridged.materials == BotanicalMaterialCatalog::defaultBinding(def->legacySpecies),
          "default bridge keeps species default binding");

    tree::TreeParameters canonical = bridged;
    BotanicalLayerConfig* bark = plant.layer(BotanicalLayerType::BarkSurface);
    check(bark != nullptr, "bark layer exists");
    if (bark) {
        bark->materialProfile = "bark.quercus-ilex";
        bark->materialIndex = 28;
        canonical = BotanicalPlantBridge::toTreeParameters(plant, *def);
        check(canonical.materials.trunkBark == "bark.quercus-ilex" &&
                  canonical.materials.branchBark == "bark.quercus-ilex",
              "canonical bark.<slug> overrides both bark slots");
        check(canonical.materials.rootBark == bridged.materials.rootBark &&
                  canonical.materials.exposedRoot == bridged.materials.exposedRoot &&
                  canonical.materials.deadwood == bridged.materials.deadwood &&
                  canonical.materials.detailWood == bridged.materials.detailWood,
              "bark profile override leaves root/wood slots unchanged");
        check(canonical.barkMaterialBase == 28,
              "bark profile mapping preserves legacy material index");
    }

    plant = BotanicalPlant::create(*def, "bridge-mapping-2", 42u);
    if (BotanicalLayerConfig* structural =
            plant.layer(BotanicalLayerType::StructuralSystem)) {
        structural->materialProfile = "wood.quercus-ilex";
        const tree::TreeParameters woodParams =
            BotanicalPlantBridge::toTreeParameters(plant, *def);
        check(woodParams.materials.exposedRoot == "wood.quercus-ilex" &&
                  woodParams.materials.deadwood == "wood.quercus-ilex" &&
                  woodParams.materials.detailWood == "wood.quercus-ilex",
              "canonical wood.<slug> overrides all three wood slots");
        check(woodParams.materials.trunkBark == bridged.materials.trunkBark &&
                  woodParams.materials.branchBark == bridged.materials.branchBark &&
                  woodParams.materials.rootBark == bridged.materials.rootBark,
              "wood profile override preserves bark/root slots");
    }

    plant = BotanicalPlant::create(*def, "bridge-mapping-3", 42u);
    if (BotanicalLayerConfig* roots = plant.layer(BotanicalLayerType::Roots)) {
        roots->materialProfile = "root.quercus-ilex";
        const tree::TreeParameters rootParams =
            BotanicalPlantBridge::toTreeParameters(plant, *def);
        check(rootParams.materials.rootBark == "root-bark.quercus-ilex",
              "legacy root.<slug> maps to canonical root-bark.<slug>");
        roots->materialProfile = "root-bark.quercus-robur";
        const tree::TreeParameters rootBarkParams =
            BotanicalPlantBridge::toTreeParameters(plant, *def);
        check(rootBarkParams.materials.rootBark == "root-bark.quercus-robur",
              "exact canonical root-bark.<slug> maps directly");
        check(rootParams.materials.trunkBark == bridged.materials.trunkBark &&
                  rootParams.materials.exposedRoot == bridged.materials.exposedRoot,
              "root mapping leaves other slots unchanged");
    }

    // Known-but-unavailable canonical identity is preserved and accepted.
    plant = BotanicalPlant::create(*def, "bridge-unavailable", 42u);
    if (BotanicalLayerConfig* unavailableBark =
            plant.layer(BotanicalLayerType::BarkSurface)) {
        unavailableBark->materialProfile = "bark.fagus-sylvatica";
        const tree::TreeParameters unavailable =
            BotanicalPlantBridge::toTreeParameters(plant, *def);
        check(unavailable.materials.trunkBark == "bark.fagus-sylvatica" &&
                  unavailable.materials.branchBark == "bark.fagus-sylvatica",
              "known-unavailable canonical profile maps unchanged");
        check(BotanicalMaterialCatalog::validateBinding(unavailable.materials, nullptr),
              "known-unavailable mapped binding remains valid");
        ::BotanicalMaterialResolution resolution;
        check(BotanicalMaterialCatalog::resolve(unavailable.materials.trunkBark,
                                                resolution, nullptr) &&
                  !resolution.available(),
              "known-unavailable mapped identity resolves unavailable");
    }

    // Variant profiles and non-wood layers must never rewrite the binding, but
    // legacy indices and enable flags still apply exactly as before.
    for (const char* variant : {"bark.quercus-suber.alt",
                                "bark.quercus-suber.corked-aged",
                                "bark.arbutus-unedo.peeling",
                                "bark.quercus-suber"}) {
        plant = BotanicalPlant::create(*def, std::string("variant-") + variant, 42u);
        if (BotanicalLayerConfig* barkLayer =
                plant.layer(BotanicalLayerType::BarkSurface)) {
            barkLayer->materialProfile = variant;
            barkLayer->materialIndex = 29;
            const tree::TreeParameters p =
                BotanicalPlantBridge::toTreeParameters(plant, *def);
            check(p.barkMaterialBase == 29,
                  "variant profile still maps legacy bark material index");
            if (std::string(variant) == "bark.quercus-suber") {
                check(p.materials.trunkBark == "bark.quercus-suber",
                      "canonical exact base profile maps");
            } else {
                check(p.materials == bridged.materials,
                      "noncanonical variant leaves semantic binding unchanged: " +
                          std::string(variant));
            }
        }
    }
    for (const auto& [layerType, profile, label] :
         std::array<std::tuple<BotanicalLayerType, const char*, const char*>, 4>{{
             {BotanicalLayerType::Roots, "root.quercus-suber.alt", "root variant"},
             {BotanicalLayerType::StructuralSystem, "wood.quercus-suber.alt", "wood variant"},
             {BotanicalLayerType::Foliage, "leaf.fagus-sylvatica", "leaf profile"},
             {BotanicalLayerType::Reproductive, "reproductive.quercus-ilex", "reproductive profile"},
         }}) {
        plant = BotanicalPlant::create(*def, std::string("nonslot-") + label, 42u);
        if (BotanicalLayerConfig* layer = plant.layer(layerType)) {
            layer->materialProfile = profile;
            const tree::TreeParameters p =
                BotanicalPlantBridge::toTreeParameters(plant, *def);
            check(p.materials == bridged.materials,
                  std::string("non-slot/variant profile leaves binding unchanged: ") + label);
        }
    }

    // Enabled flags and legacy material indices remain behaviorally identical.
    plant = BotanicalPlant::create(*def, "bridge-disable", 42u);
    if (auto* roots = plant.layer(BotanicalLayerType::Roots)) roots->enabled = false;
    if (auto* foliage = plant.layer(BotanicalLayerType::Foliage)) {
        foliage->enabled = false;
        foliage->materialIndex = 11;
    }
    if (auto* reproductive = plant.layer(BotanicalLayerType::Reproductive))
        reproductive->enabled = false;
    const tree::TreeParameters disabled =
        BotanicalPlantBridge::toTreeParameters(plant, *def);
    check(!disabled.rootsEnabled && !disabled.foliage.enabled &&
              disabled.foliage.materialIndex == 11 &&
              !disabled.flowersEnabled && !disabled.fruitsEnabled,
          "bridge preserves legacy enable flags and material indices");
}

bool sameTreeGeometry(const tree::TreeGenerator& a,
                      const tree::TreeGenerator& b) {
    if (a.nodes.size() != b.nodes.size() ||
        a.roots.size() != b.roots.size() ||
        a.detailSegments.size() != b.detailSegments.size() ||
        a.foliage.size() != b.foliage.size() ||
        a.features.size() != b.features.size())
        return false;
    for (std::size_t i = 0; i < a.nodes.size(); ++i) {
        const tree::TreeNode& x = a.nodes[i];
        const tree::TreeNode& y = b.nodes[i];
        if (x.position != y.position || x.radius != y.radius ||
            x.parent != y.parent || x.depth != y.depth ||
            x.branchOrder != y.branchOrder || x.dead != y.dead ||
            x.broken != y.broken || x.trunk != y.trunk)
            return false;
    }
    for (std::size_t i = 0; i < a.roots.size(); ++i) {
        const tree::RootNode& x = a.roots[i];
        const tree::RootNode& y = b.roots[i];
        if (x.position != y.position || x.radius != y.radius ||
            x.parent != y.parent || x.depth != y.depth ||
            x.branchOrder != y.branchOrder || x.exposed != y.exposed)
            return false;
    }
    for (std::size_t i = 0; i < a.detailSegments.size(); ++i) {
        const tree::TreeSegment& x = a.detailSegments[i];
        const tree::TreeSegment& y = b.detailSegments[i];
        if (x.start != y.start || x.end != y.end || x.r1 != y.r1 ||
            x.r2 != y.r2 || x.depth != y.depth ||
            x.branchOrder != y.branchOrder || x.kind != y.kind ||
            x.dead != y.dead || x.exposed != y.exposed)
            return false;
    }
    for (std::size_t i = 0; i < a.foliage.size(); ++i) {
        const tree::FoliageCluster& x = a.foliage[i];
        const tree::FoliageCluster& y = b.foliage[i];
        if (x.center != y.center || x.axisX != y.axisX ||
            x.axisY != y.axisY || x.axisZ != y.axisZ ||
            x.halfX != y.halfX || x.halfY != y.halfY ||
            x.halfZ != y.halfZ || x.leafShape != y.leafShape)
            return false;
    }
    for (std::size_t i = 0; i < a.features.size(); ++i) {
        const tree::BotanicalFeature& x = a.features[i];
        const tree::BotanicalFeature& y = b.features[i];
        if (x.type != y.type || x.center != y.center ||
            x.axisX != y.axisX || x.axisY != y.axisY ||
            x.axisZ != y.axisZ || x.halfX != y.halfX ||
            x.halfY != y.halfY || x.halfZ != y.halfZ ||
            x.season != y.season || x.mature != y.mature ||
            x.isFlower != y.isFlower)
            return false;
    }
    return true;
}

void testFoliagePlacementInvariance() {
    tree::TreeParameters base = tree::treeSpeciesParameters(
        tree::TreeSpeciesId::CorkOak, tree::TreeAgeStage::Mature, 42);
    // Keep the test deterministic and fast while retaining roots, details and
    // a non-trivial foliage-cluster set.
    base.maxIterations = std::min(base.maxIterations, 140);
    base.attractorCount = std::min(base.attractorCount, 600);

    tree::TreeGenerator baseline;
    baseline.params = base;
    baseline.generate();
    check(baseline.nodes.size() > 2, "invariance baseline has skeleton nodes");
    check(!baseline.roots.empty(), "invariance baseline has roots");
    check(!baseline.foliage.empty(), "invariance baseline has foliage clusters");

    const auto mutations = materialMutations();
    for (const Mutation& mutation : mutations) {
        tree::TreeParameters q = base;
        mutation.apply(q);
        tree::TreeGenerator variant;
        variant.params = q;
        variant.generate();
        check(sameTreeGeometry(baseline, variant),
              "material-only change preserves all tree geometry: " + mutation.name);
    }

    // Extended Terminal path: a geometry field selects the extended path; a
    // palette/material edit must still keep placement geometry identical.
    tree::TreeParameters extendedBase = base;
    extendedBase.foliage.orientationTilt = 0.2f;
    tree::TreeGenerator extendedBaseline;
    extendedBaseline.params = extendedBase;
    extendedBaseline.generate();
    tree::TreeParameters extendedMaterial = extendedBase;
    extendedMaterial.foliage.primaryColor = glm::vec3(0.7f, 0.2f, 0.1f);
    extendedMaterial.foliage.youngColor = glm::vec3(0.8f, 0.6f, 0.1f);
    extendedMaterial.foliage.marginSerration = 0.9f;
    extendedMaterial.materials.trunkBark = "bark.quercus-ilex";
    tree::TreeGenerator extendedVariant;
    extendedVariant.params = extendedMaterial;
    extendedVariant.generate();
    check(sameTreeGeometry(extendedBaseline, extendedVariant),
          "extended foliage path keeps placement under material-only edits");

    // Sanity check: a genuine geometry edit changes placement/extents.
    tree::TreeParameters geometryEdit = base;
    geometryEdit.foliage.size *= 1.5f;
    tree::TreeGenerator geometryVariant;
    geometryVariant.params = geometryEdit;
    geometryVariant.generate();
    check(!sameTreeGeometry(baseline, geometryVariant),
          "genuine foliage geometry edit changes placement/extents");
}

void testActiveTestShapeChangeClassification() {
    // Mirrors MyApp's ActiveTreeParamsChangedEvent branches: geometry change
    // reloads, material-only change takes the explicit temporary TestShape
    // refresh fallback, and light-only change needs no TestShape reload (the
    // active tab snapshot updates the emitter on the next frame).
    enum class Action { None, Reload };
    auto classify = [](const tree::TreeParameters& previous,
                       const tree::TreeParameters& next) {
        if (!previous.sameGeometry(next)) return Action::Reload;
        if (!previous.sameMaterial(next)) return Action::Reload;
        return Action::None;
    };
    const tree::TreeParameters base = tree::treeSpeciesParameters(
        tree::TreeSpeciesId::CorkOak, tree::TreeAgeStage::Mature, 42);
    tree::TreeParameters geometry = base;
    geometry.seed += 1;
    check(classify(base, geometry) == Action::Reload,
          "active TestShape geometry change requests reload");
    tree::TreeParameters material = base;
    material.materials.trunkBark = "bark.quercus-ilex";
    check(classify(base, material) == Action::Reload,
          "active TestShape semantic-binding change is not silently ignored");
    tree::TreeParameters bark = base;
    bark.barkRoughness += 0.1f;
    check(classify(base, bark) == Action::Reload,
          "active TestShape bark appearance change is not silently ignored");
    tree::TreeParameters light = base;
    light.emitLight = true;
    light.lightIntensity += 25.0f;
    check(classify(base, light) == Action::None && !base.sameLight(light),
          "active TestShape light-only change refreshes emitter without reload");
    check(classify(base, base) == Action::None,
          "active TestShape unchanged parameters need no reload");
}

void testTreeWidgetMaterialPreviewRefresh() {
    tree::TreeParameters base = tree::treeSpeciesParameters(
        tree::TreeSpeciesId::CorkOak, tree::TreeAgeStage::Mature, 42);
    std::vector<TreeWidget::PreviewLeaf> leaves;
    for (int i = 0; i < 3; ++i) {
        TreeWidget::PreviewLeaf leaf;
        leaf.center = glm::vec2(0.1f * static_cast<float>(i), 0.2f);
        leaf.axis = glm::vec2(1.0f, 0.0f);
        leaf.halfLong = 0.04f + 0.01f * static_cast<float>(i);
        leaf.halfShort = 0.02f;
        leaf.shape = tree::FoliageShape::Elliptic;
        leaf.tint = 0.2f + 0.2f * static_cast<float>(i);
        leaf.ageTint = 0.5f;
        leaf.sunTint = 0.6f;
        leaf.evaluatedColor = (i == 1);
        leaves.push_back(leaf);
    }
    TreeWidget::refreshPreviewMaterial(leaves, base);
    const auto before = leaves;
    tree::TreeParameters changed = base;
    changed.foliage.primaryColor = glm::vec3(0.8f, 0.1f, 0.2f);
    changed.foliage.secondaryColor = glm::vec3(0.2f, 0.7f, 0.1f);
    changed.foliage.youngColor = glm::vec3(0.9f, 0.8f, 0.2f);
    changed.foliage.shadowColor = glm::vec3(0.1f, 0.5f, 0.1f);
    changed.foliage.sunColor = glm::vec3(0.7f, 0.8f, 0.2f);
    TreeWidget::refreshPreviewMaterial(leaves, changed);
    check(leaves.size() == before.size(), "preview leaf count unchanged by material refresh");
    bool colorChanged = false;
    for (std::size_t i = 0; i < leaves.size(); ++i) {
        check(leaves[i].center == before[i].center &&
                  leaves[i].axis == before[i].axis &&
                  leaves[i].halfLong == before[i].halfLong &&
                  leaves[i].halfShort == before[i].halfShort &&
                  leaves[i].shape == before[i].shape &&
                  leaves[i].tint == before[i].tint &&
                  leaves[i].ageTint == before[i].ageTint &&
                  leaves[i].sunTint == before[i].sunTint &&
                  leaves[i].evaluatedColor == before[i].evaluatedColor,
              "preview geometry/metadata preserved during material refresh");
        colorChanged = colorChanged || leaves[i].color != before[i].color;
    }
    check(colorChanged, "preview colours refresh without skeleton regeneration");
    const auto repeated = leaves;
    TreeWidget::refreshPreviewMaterial(leaves, changed);
    check(leaves.size() == repeated.size() && leaves[0].color == repeated[0].color &&
              leaves[1].color == repeated[1].color && leaves[2].color == repeated[2].color,
          "preview material refresh deterministic");
}

} // namespace

int main() {
    testDefaultBindingAndValidation();
    testSpeciesDefaultsAndGeometryRegression();
    testComparisonsAndHashes();
    testLegacyHashGolden();
    testBarkAppearanceMorphologySplit();
    testBotanicalBridgeMapping();
    testFoliagePlacementInvariance();
    testActiveTestShapeChangeClassification();
    testTreeWidgetMaterialPreviewRefresh();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
