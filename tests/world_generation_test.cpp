// Phase 11 deterministic integrated world generation CPU acceptance suite.
// Covers world identity/config/codec, independent deterministic stage streams,
// dependency graph ordering/missing prerequisites/cycles/invalidation,
// full staged generation over existing terrain/environment/climate/hydrology/
// erosion/surface/ecosystem/vegetation/linear systems, selective reuse,
// regional/chunk sampling coherence, cancellation/failure recovery, surface
// formation and ecosystem feedback, route/terrain integration and manifest
// reproducibility. Pure CPU; no Vulkan dependency.

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <future>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/climate/ClimateConfig.hpp"
#include "src/world/climate/ClimateField.hpp"
#include "src/world/climate/ClimatePreset.hpp"
#include "src/world/climate/ClimateSeason.hpp"
#include "src/world/climate/ClimateWeatherState.hpp"
#include "src/world/ecosystem/EcosystemConfig.hpp"
#include "src/world/ecosystem/EcosystemField.hpp"
#include "src/world/ecosystem/EcosystemSample.hpp"
#include "src/world/ecosystem/EcosystemSpeciesCatalog.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/environment/EnvironmentFieldSample.hpp"
#include "src/world/environment/SurfaceFormationField.hpp"
#include "src/world/environment/SurfaceFormationSample.hpp"
#include "src/world/erosion/ErosionConfig.hpp"
#include "src/world/erosion/ErosionField.hpp"
#include "src/world/erosion/ErosionSample.hpp"
#include "src/world/hydrology/HydrologyConfig.hpp"
#include "src/world/hydrology/HydrologyField.hpp"
#include "src/world/hydrology/HydrologySample.hpp"
#include "src/world/linear/LinearFeature.hpp"
#include "src/world/linear/LinearFeatureConfig.hpp"
#include "src/world/linear/LinearFeatureControlPoint.hpp"
#include "src/world/linear/LinearFeatureNetwork.hpp"
#include "src/world/linear/LinearRouteRequest.hpp"
#include "src/world/linear/RoadModifiedTerrainSurface.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
#include "src/world/terrain/GeologicalTerrainSurface.hpp"
#include "src/world/terrain/OpenWorldSurface.hpp"
#include "src/world/vegetation/VegetationDensityField.hpp"
#include "src/world/vegetation/VegetationDensitySample.hpp"
#include "src/world/worldgen/WorldChunkSampler.hpp"
#include "src/world/worldgen/WorldGenerationCache.hpp"
#include "src/world/worldgen/WorldGenerationChunkGrid.hpp"
#include "src/world/worldgen/WorldGenerationConfig.hpp"
#include "src/world/worldgen/WorldGenerationCoordinator.hpp"
#include "src/world/worldgen/WorldGenerationData.hpp"
#include "src/world/worldgen/WorldGenerationDebugChannel.hpp"
#include "src/world/worldgen/WorldGenerationDependencyGraph.hpp"
#include "src/world/worldgen/WorldGenerationManifest.hpp"
#include "src/world/worldgen/WorldGenerationQuality.hpp"
#include "src/world/worldgen/WorldGenerationRegion.hpp"
#include "src/world/worldgen/WorldGenerationResult.hpp"
#include "src/world/worldgen/WorldGenerationSeed.hpp"
#include "src/world/worldgen/WorldGenerationStage.hpp"
#include "src/world/worldgen/WorldGenesisConfig.hpp"
#include "src/world/worldgen/WorldIdentity.hpp"

namespace {

int checks = 0;
int failures = 0;

void check(bool condition, const std::string& name) {
    ++checks;
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << name << std::endl;
    }
}

bool near(float a, float b, float eps = 1.0e-3f) {
    return std::isfinite(a) && std::isfinite(b) &&
           std::fabs(a - b) <= eps;
}

bool finite(float v) { return std::isfinite(v); }

WorldGenerationConfig makeConfig(bool fibonacci = false) {
    WorldGenerationConfig config;
    config.genesis.enabled = true;
    config.genesis.seed = 0x51A7F00Du;
    config.genesis.quality = WorldGenerationQuality::Standard;
    config.genesis.resolutionScale = 1.0f;
    config.genesis.worldSizeMeters = 512.0f;
    config.genesis.chunkSizeMeters = 128.0f;
    config.genesis.enabledStages = kAllWorldGenerationStagesMask;
    config.algorithm = fibonacci ? OpenWorldTerrainAlgorithm::FibonacciCurves
                                 : OpenWorldTerrainAlgorithm::ClassicFbm;
    config.bounds = BoundingBox(glm::vec3(-256.0f, -128.0f, -256.0f),
                                glm::vec3(256.0f, 512.0f, 256.0f));
    config.waterLevelMeters = -64.0f;
    config.terrainTileSize = 16.0f;

    config.classicFbm.amplitude = 150.0f;
    config.classicFbm.frequency = 1.0f / 192.0f;
    config.classicFbm.offset = -8.0f;
    config.classicFbm.octaves = 6;
    config.classicFbm.gain = 0.5f;
    config.classicFbm.inflation = 0.1f;
    config.classicFbm.smoothness = 0.3f;
    config.classicFbm.baseShape = OpenWorldSurface::BaseShape::CappedCylinder;
    config.classicFbm.waterLevel = -64.0f;
    config.classicFbm.flattenOpenFields = true;
    config.classicFbm.flattenTargetOffset = 0.25f;
    config.classicFbm.flattenBiomeScale = 1.0f / 128.0f;
    config.classicFbm.flattenBiomeThreshold = 0.44f;
    config.classicFbm.flattenBiomeBlend = 0.16f;
    config.classicFbm.flattenBiomeSeed = 19.0f;
    config.classicFbm.flattenEdgeSoftness = 6.0f;
    config.classicFbm.ridgedMountains = true;
    config.classicFbm.ridgeAmplitude = 55.0f;
    config.classicFbm.ridgeFrequency = 1.0f / 72.0f;
    config.classicFbm.ridgeOctaves = 3;
    config.classicFbm.ridgeSeed = 7.0f;

    config.fibonacci.mapWidth = 512.0f;
    config.fibonacci.mapDepth = 512.0f;
    config.fibonacci.baseElevation = -8.0f;
    config.fibonacci.maxHeight = 260.0f;
    config.fibonacci.amplitude = 1.0f;
    config.fibonacci.primaryLength = 240.0f;
    config.fibonacci.primaryRidgeWidth = 72.0f;
    config.fibonacci.primaryRidgeAmplitude = 90.0f;
    config.fibonacci.primaryCurveDensity = 1.0f;
    config.fibonacci.hierarchyDepth = 2;
    config.fibonacci.fibonacciLevels = 4;
    config.fibonacci.curveDetailLevel = 8;
    config.fibonacci.columnSamplingResolution = 16.0f;
    config.fibonacci.waterLevel = -64.0f;
    config.fibonacci.flattenTargetOffset = 0.25f;
    config.fibonacci.flattenBiomeScale = 1.0f / 128.0f;
    config.fibonacci.flattenBiomeThreshold = 0.44f;
    config.fibonacci.flattenBiomeBlend = 0.16f;
    config.fibonacci.flattenEdgeSoftness = 6.0f;
    config.fibonacci.valleyDepth = 28.0f;
    config.fibonacci.valleyWidth = 80.0f;
    config.fibonacci.maxHeightContribution = 120.0f;

    config.environment.enabled = true;
    config.environment.seed = 0x5F1B0A21u;
    config.environment.sampleStepMeters = 16.0f;
    config.environment.cacheCapacity = 4096u;
    config.environment.formation.enabled = true;
    config.environment.formation.intensity = 0.7f;
    config.environment.formation.regionalStructureScaleMeters = 420.0f;
    config.environment.formation.mountainFormationStrength = 0.8f;
    config.environment.formation.valleyFormationStrength = 0.7f;
    config.environment.formation.geologicalLayerInfluence = 0.6f;
    config.environment.formation.fineDetailIntensity = 0.35f;
    config.environment.formation.refinementLevel = 2;
    config.environment.formation.lodDetailLimit = 2;
    config.environment.formation.horizontalDisplacementMeters = 4.0f;

    config.climate.enabled = true;
    config.climate.seed = 0x434C494Du;
    config.climate.preset = ClimatePreset::Temperate;
    config.climate.resolutionMeters = 64.0f;
    config.climate.season = ClimateSeason::Spring;
    config.climate.weatherState = ClimateWeatherState::Clear;
    config.climate.precipitationMmPerYear = 1050.0f;
    config.climate.baseTemperatureC = 12.0f;
    config.climate.regionalMoisture = 0.62f;

    config.hydrology.enabled = true;
    config.hydrology.seed = 0x48594452u;
    config.hydrology.resolutionMeters = 64.0f;
    config.hydrology.minChannelContributingAreaMeters2 = 8000.0f;
    config.hydrology.flowAlgorithm = HydrologyFlowAlgorithm::D8;
    config.hydrology.depressionMode = HydrologyDepressionMode::PreserveBasins;
    config.hydrology.lakeSensitivity = 0.55f;
    config.hydrology.wetlandSensitivity = 0.55f;

    config.erosion.enabled = true;
    config.erosion.seed = 0x45524F53u;
    config.erosion.resolutionMeters = 64.0f;
    config.erosion.iterations = 2;
    config.erosion.hydraulicErosion = true;
    config.erosion.thermalErosion = true;
    config.erosion.geologicalWeathering = true;
    config.erosion.recalculateHydrology = true;
    config.erosion.erosionIntensity = 0.9f;
    config.erosion.maxErosionDepthMeters = 5.0f;
    config.erosion.maxDepositionHeightMeters = 4.0f;

    config.surfaceFormation.enabled = true;
    config.surfaceFormation.resolutionMeters = 64.0f;
    config.surfaceFormation.geologyInfluence = 0.75f;
    config.surfaceFormation.erosionInfluence = 0.65f;
    config.surfaceFormation.hydrologyInfluence = 0.7f;
    config.surfaceFormation.climateInfluence = 0.45f;
    config.surfaceFormation.organicMatterRate = 0.55f;
    config.surfaceFormation.materialTint = {0.55f, 0.48f, 0.36f};

    config.ecosystem.enabled = true;
    config.ecosystem.seed = 0xEC0523A1u;
    config.ecosystem.preset = EcosystemPreset::TemperateMixedForest;
    config.ecosystem.resolutionMeters = 64.0f;
    config.ecosystem.simulationYears = 70.0f;
    config.ecosystem.rootSoilFeedback = true;
    config.ecosystem.rootSoilInfluence = 0.5f;

    config.vegetationDensity.enabled = true;
    config.vegetationDensity.seed = 0x5EEDBEEFu;
    config.vegetationDensity.globalDensity = 1.0f;
    config.vegetationDensity.lodDistanceMeters = 256.0f;

    config.linearFeatures.enabled = true;
    config.linearFeatures.seed = 0x4C465452u;
    config.linearFeatures.terrainModificationEnabled = true;
    config.linearFeatures.vegetationClearanceEnabled = true;
    config.linearFeatures.terrainGridStepMeters = 8.0f;
    config.linearFeatures.paintTileMeters = 4.0f;
    return config;
}

double digestData(const WorldGenerationData& data) {
    double sum = 0.0;
    for (int iz = -2; iz <= 2; ++iz) {
        for (int ix = -2; ix <= 2; ++ix) {
            const float x = ix * 70.0f;
            const float z = iz * 70.0f;
            sum += data.finalHeightSurface
                       ? data.finalHeightSurface->getHeightAt(x, z)
                       : 0.0;
            EnvironmentFieldSample env;
            if (data.environmentField &&
                data.environmentField->sample(x, z, env))
                sum += env.moisture * 3.0 + env.slope;
            HydrologySample h;
            if (data.hydrologyField && data.hydrologyField->sample(x, z, h))
                sum += h.waterProximity + h.hydrologyMoisture +
                       h.wetlandSuitability;
            SurfaceFormationSample sf;
            if (data.surfaceFormationField &&
                data.surfaceFormationField->sample(x, z, sf))
                sum += sf.moisture + sf.organicMatter + sf.alluvium;
            EcosystemSample eco;
            if (data.ecosystemField && data.ecosystemField->sample(x, z, eco))
                sum += eco.canopyCoverage + eco.speciesDiversity;
            VegetationDensitySample v;
            if (data.vegetationDensityField &&
                data.vegetationDensityField->sampleProfile(x, z, 0, v))
                sum += v.density;
        }
    }
    return sum;
}

void testStagesAndGraph() {
    check(kWorldGenerationStageCount == 9, "nine generation stages");
    for (int i = 0; i < static_cast<int>(kWorldGenerationStageCount); ++i) {
        const auto stage = static_cast<WorldGenerationStage>(i);
        check(worldGenerationStageFromName(
                  worldGenerationStageName(stage)) == stage,
              "stage name round trip " + std::to_string(i));
        check(worldGenerationStageFromName(
                  worldGenerationStageLetter(stage)) == stage,
              "stage letter round trip " + std::to_string(i));
        check(worldGenerationStageAlgorithmVersion(stage) != nullptr &&
                  std::string(worldGenerationStageAlgorithmVersion(stage))
                      .size() > 2,
              "stage algorithm version present " + std::to_string(i));
        check(worldGenerationStageFromValue(i) == stage,
              "stage value round trip " + std::to_string(i));
    }
    check(worldGenerationStageFromValue(-1) ==
              WorldGenerationStage::Foundation,
          "invalid stage value falls back");
    check(worldGenerationStageFromName("unknown") ==
              WorldGenerationStage::Foundation,
          "invalid stage name falls back");

    check(std::string(worldGenerationQualityName(
                         WorldGenerationQuality::Draft)) == "Draft" &&
              std::string(worldGenerationQualityName(
                         WorldGenerationQuality::High)) == "High",
          "quality names");
    check(worldGenerationQualityFromName("draft") ==
              WorldGenerationQuality::Draft &&
              worldGenerationQualityFromName("high") ==
              WorldGenerationQuality::High &&
              worldGenerationQualityFromName("bogus") ==
              WorldGenerationQuality::Standard,
          "quality parser/fallback");
    check(worldGenerationQualityResolutionScale(
              WorldGenerationQuality::Draft) > 1.0f &&
              worldGenerationQualityResolutionScale(
                  WorldGenerationQuality::Standard) == 1.0f &&
              worldGenerationQualityResolutionScale(
                  WorldGenerationQuality::High) < 1.0f,
          "quality resolution scales");

    WorldGenerationDependencyGraph graph;
    std::string error;
    std::vector<WorldGenerationStage> cycle;
    check(graph.validate(kAllWorldGenerationStagesMask, &error, &cycle),
          "canonical graph validates all stages");
    check(error.empty() && cycle.empty(), "canonical graph no issues");
    std::vector<WorldGenerationStage> order;
    check(graph.topologicalOrder(kAllWorldGenerationStagesMask, order),
          "canonical topological order succeeds");
    bool ordered = order.size() == kWorldGenerationStageCount;
    for (std::size_t i = 0; i < order.size() && ordered; ++i)
        ordered = static_cast<int>(order[i]) == static_cast<int>(i);
    check(ordered, "canonical topological order A..I");
    check(graph.prerequisitesOf(WorldGenerationStage::Hydrology) ==
              worldGenerationStageBit(
                  WorldGenerationStage::Climate),
          "hydrology requires climate");
    check((graph.dependentsOf(WorldGenerationStage::LandscapeEvolution) &
           worldGenerationStageBit(
               WorldGenerationStage::SurfaceFormation)) != 0u,
          "surface depends on landscape evolution");
    check(graph.withPrerequisites(
              worldGenerationStageBit(WorldGenerationStage::Ecosystems)) ==
              static_cast<WorldGenerationStageMask>(0x7Fu),
          "withPrerequisites includes A..G");
    check(graph.invalidatedStages(
              worldGenerationStageBit(WorldGenerationStage::Foundation),
              kAllWorldGenerationStagesMask) ==
              kAllWorldGenerationStagesMask,
          "foundation invalidates all stages");
    check(graph.invalidatedStages(
              worldGenerationStageBit(WorldGenerationStage::Climate),
              kAllWorldGenerationStagesMask) ==
              static_cast<WorldGenerationStageMask>(0x1FCu),
          "climate invalidates C..I");
    check(graph.invalidatedStages(
              worldGenerationStageBit(WorldGenerationStage::Ecosystems),
              kAllWorldGenerationStagesMask) ==
              static_cast<WorldGenerationStageMask>(0x1C0u),
          "ecosystems invalidates G..I");
    check(graph.invalidatedStages(
              worldGenerationStageBit(
                  WorldGenerationStage::EnvironmentPreparation),
              kAllWorldGenerationStagesMask) ==
              static_cast<WorldGenerationStageMask>(0x100u),
          "environment only invalidates itself");
    check(graph.invalidatedStages(0u, kAllWorldGenerationStagesMask) == 0u,
          "no changed stages invalidates nothing");

    // Missing prerequisite.
    check(!graph.validate(worldGenerationStageBit(
                              WorldGenerationStage::Hydrology),
                          &error, &cycle),
          "missing prerequisite fails validation");
    check(error.find("requires") != std::string::npos,
          "missing prerequisite reports error text");
    check(graph.validate(worldGenerationStageBit(
                             WorldGenerationStage::Foundation) |
                             worldGenerationStageBit(
                                 WorldGenerationStage::GeologicalStructure),
                         &error) &&
              graph.validate(worldGenerationStageBit(
                                 WorldGenerationStage::Foundation) |
                                 worldGenerationStageBit(
                                     WorldGenerationStage::GeologicalStructure) |
                                 worldGenerationStageBit(
                                     WorldGenerationStage::Climate),
                             &error),
          "prefix stage subsets validate");

    // Custom cycle / self dependency / unknown bits.
    WorldGenerationDependencyGraph custom;
    custom.clear();
    custom.addDependency(WorldGenerationStage::Foundation,
                         WorldGenerationStage::GeologicalStructure);
    custom.addDependency(WorldGenerationStage::GeologicalStructure,
                         WorldGenerationStage::Foundation);
    check(!custom.validate(
              worldGenerationStageBit(WorldGenerationStage::Foundation) |
                  worldGenerationStageBit(
                      WorldGenerationStage::GeologicalStructure),
              &error, &cycle),
          "cyclic dependency detected");
    check(!cycle.empty() && error.find("cycle") != std::string::npos,
          "cycle diagnostic populated");
    std::vector<WorldGenerationStage> customOrder;
    check(!custom.topologicalOrder(
              worldGenerationStageBit(WorldGenerationStage::Foundation) |
                  worldGenerationStageBit(
                      WorldGenerationStage::GeologicalStructure),
              customOrder),
          "topological order refuses cycle");
    WorldGenerationDependencyGraph self;
    self.clear();
    self.addDependency(WorldGenerationStage::Foundation,
                       WorldGenerationStage::Foundation);
    check(!self.validate(worldGenerationStageBit(
                             WorldGenerationStage::Foundation),
                         &error),
          "self dependency detected");
    check(!graph.addDependency(
              static_cast<WorldGenerationStage>(99),
              WorldGenerationStage::Foundation) &&
              !graph.validate(static_cast<WorldGenerationStageMask>(0xFFFFu),
                              &error),
          "unknown stage bits/invalid edge rejected");
    graph.removeDependency(WorldGenerationStage::Climate,
                           WorldGenerationStage::GeologicalStructure);
    check((graph.prerequisitesOf(WorldGenerationStage::Climate) &
           worldGenerationStageBit(
               WorldGenerationStage::GeologicalStructure)) == 0u,
          "remove dependency");
    graph.resetCanonical();
    check(graph.prerequisitesOf(WorldGenerationStage::Climate) ==
              worldGenerationStageBit(
                  WorldGenerationStage::GeologicalStructure),
          "reset canonical restores edge");
}

void testConfigAndIdentity() {
    WorldGenesisConfig genesis;
    genesis.sanitize();
    check(!genesis.enabled, "world genesis default disabled");
    check(genesis.quality == WorldGenerationQuality::Standard,
          "world genesis default quality");
    check(genesis.enabledStages == kAllWorldGenerationStagesMask,
          "world genesis default all stages");
    check(near(genesis.resolutionScale, 1.0f), "world genesis default scale");
    genesis.seed = 123u;
    genesis.quality = WorldGenerationQuality::High;
    genesis.resolutionScale = 1.5f;
    genesis.worldSizeMeters = 2048.0f;
    genesis.chunkSizeMeters = 256.0f;
    genesis.enabledStages =
        static_cast<WorldGenerationStageMask>(0x0FFFu);
    genesis.regenerateStageMask =
        static_cast<WorldGenerationStageMask>(0x0FFFu);
    genesis.sanitize();
    check(genesis.enabledStages == kAllWorldGenerationStagesMask &&
              genesis.regenerateStageMask == kAllWorldGenerationStagesMask,
          "genesis mask sanitize");
    const geojson::Value genesisJson = genesis.toJson();
    WorldGenesisConfig decoded;
    decoded.fromJson(genesisJson);
    decoded.regenerateStageMask = 0u;
    check(decoded.seed == genesis.seed &&
              decoded.quality == genesis.quality &&
              near(decoded.resolutionScale, genesis.resolutionScale) &&
              near(decoded.worldSizeMeters, genesis.worldSizeMeters) &&
              near(decoded.chunkSizeMeters, genesis.chunkSizeMeters) &&
              decoded.enabledStages == genesis.enabledStages,
          "genesis JSON round trip");
    WorldGenesisConfig badGenesis;
    badGenesis.enabled = true;
    badGenesis.quality = static_cast<WorldGenerationQuality>(99);
    badGenesis.resolutionScale = -5.0f;
    badGenesis.worldSizeMeters = 10.0f;
    badGenesis.chunkSizeMeters = 1.0e9f;
    badGenesis.enabledStages = 0xFFFFu;
    badGenesis.regenerateStageMask = 0xFFFFu;
    badGenesis.sanitize();
    check(badGenesis.quality == WorldGenerationQuality::Standard &&
              near(badGenesis.resolutionScale, 0.25f) &&
              badGenesis.worldSizeMeters >= 256.0f &&
              badGenesis.chunkSizeMeters <= badGenesis.worldSizeMeters &&
              badGenesis.enabledStages == kAllWorldGenerationStagesMask &&
              badGenesis.regenerateStageMask == kAllWorldGenerationStagesMask,
          "genesis sanitize bounds/enums");

    WorldGenerationConfig config = makeConfig();
    config.sanitize();
    const WorldIdentity id1 = makeWorldIdentity(config);
    const WorldIdentity id2 = makeWorldIdentity(config);
    check(id1.valid && id1.id == id2.id &&
              id1.configHash == id2.configHash &&
              id1.seed == config.genesis.seed &&
              id1.algorithmVersion == kWorldGenerationAlgorithmVersion,
          "world identity deterministic");
    WorldGenerationConfig other = config;
    other.vegetationDensity.globalDensity = 0.4f;
    const WorldIdentity id3 = makeWorldIdentity(other);
    check(id3.configHash != id1.configHash && id3.id != id1.id,
          "world identity changes with configuration");

    const WorldGenerationConfig effective =
        WorldGenerationCoordinator::effectiveConfig(config);
    check(effective.environment.seed != config.environment.seed &&
              effective.climate.seed != config.climate.seed &&
              effective.ecosystem.seed != config.ecosystem.seed &&
              effective.fibonacci.seed != config.fibonacci.seed,
          "effective config derives stage seeds");
    check(effective.genesis.regenerateStageMask == 0u,
          "effective config clears runtime request mask");
    check(effective.genesis.enabledStages == kAllWorldGenerationStagesMask,
          "effective config preserves stage mask");
    WorldGenerationConfig draftQuality = config;
    draftQuality.genesis.quality = WorldGenerationQuality::Draft;
    const WorldGenerationConfig effDraft =
        WorldGenerationCoordinator::effectiveConfig(draftQuality);
    check(effDraft.climate.resolutionMeters >
              effective.climate.resolutionMeters,
          "draft quality coarsens field resolution");
    WorldGenerationConfig highQuality = config;
    highQuality.genesis.quality = WorldGenerationQuality::High;
    const WorldGenerationConfig effHigh =
        WorldGenerationCoordinator::effectiveConfig(highQuality);
    check(effHigh.climate.resolutionMeters <
              effective.climate.resolutionMeters,
          "high quality refines field resolution");

    // Independent stage streams: changing one stage seed only changes that
    // stage (and graph dependents), not unrelated earlier stages.
    WorldGenerationStageMask invalid = WorldGenerationCoordinator::invalidatedStages(
        config, other);
    check(invalid == worldGenerationStageBit(
                          WorldGenerationStage::EnvironmentPreparation),
          "vegetation change invalidates only environment preparation");
    WorldGenerationConfig climateSeed = config;
    climateSeed.climate.seed ^= 0x55AA55AAu;
    invalid = WorldGenerationCoordinator::invalidatedStages(config,
                                                             climateSeed);
    check(invalid == static_cast<WorldGenerationStageMask>(0x1FCu),
          "climate seed invalidates climate and dependents only");
    WorldGenerationConfig ecoSeed = config;
    ecoSeed.ecosystem.seed ^= 0x10u;
    invalid = WorldGenerationCoordinator::invalidatedStages(config, ecoSeed);
    check(invalid == static_cast<WorldGenerationStageMask>(0x1C0u),
          "ecosystem seed invalidates ecosystems and dependents only");
    WorldGenerationConfig material = config;
    material.surfaceFormation.materialTint = {0.9f, 0.1f, 0.2f};
    invalid = WorldGenerationCoordinator::invalidatedStages(config, material);
    check(invalid == 0u,
          "material appearance change invalidates no generation stage");
    WorldGenerationConfig erosionChange = config;
    erosionChange.erosion.iterations = 5;
    invalid = WorldGenerationCoordinator::invalidatedStages(config,
                                                             erosionChange);
    check(invalid == static_cast<WorldGenerationStageMask>(0x1F0u),
          "erosion change invalidates erosion and dependents");
    WorldGenerationConfig stageMask = config;
    stageMask.genesis.enabledStages =
        static_cast<WorldGenerationStageMask>(0x7Fu);
    invalid = WorldGenerationCoordinator::invalidatedStages(config,
                                                             stageMask);
    check(invalid == 0u,
          "disabling suffix stages does not invalidate enabled prefix");
    WorldGenerationConfig enableStage = config;
    enableStage.genesis.enabledStages =
        static_cast<WorldGenerationStageMask>(0x7Fu);
    WorldGenerationConfig reEnable = enableStage;
    reEnable.genesis.enabledStages =
        kAllWorldGenerationStagesMask;
    invalid = WorldGenerationCoordinator::invalidatedStages(enableStage,
                                                             reEnable);
    check(invalid == static_cast<WorldGenerationStageMask>(0x180u),
          "newly enabled stages are invalidated");

    // Stage hashes stable/distinct per stage and seed independent.
    for (int i = 0; i < static_cast<int>(kWorldGenerationStageCount); ++i) {
        const auto stage = static_cast<WorldGenerationStage>(i);
        const auto h1 =
            WorldGenerationCoordinator::stageConfigHash(effective, stage);
        const auto h2 =
            WorldGenerationCoordinator::stageConfigHash(effective, stage);
        check(h1 == h2 && h1 != 0u,
              "stage hash deterministic " + std::to_string(i));
        if (i > 0) {
            const auto prev = WorldGenerationCoordinator::stageConfigHash(
                effective, static_cast<WorldGenerationStage>(i - 1));
            check(h1 != prev, "stage hash distinct " + std::to_string(i));
        }
    }

    // World generation settings codec and conversion.
    OpenWorldTerrainSettings settings;
    settings.worldGenesis.enabled = true;
    settings.worldGenesis.seed = 0x12345678u;
    settings.worldGenesis.quality = WorldGenerationQuality::High;
    settings.worldGenesis.chunkSizeMeters = 256.0f;
    settings.worldGenesis.enabledStages =
        static_cast<WorldGenerationStageMask>(0x7Fu);
    settings.surfaceFormation.enabled = true;
    settings.surfaceFormation.organicMatterRate = 0.8f;
    settings.surfaceFormation.materialTint = {0.4f, 0.5f, 0.6f};
    settings.sanitize();
    const geojson::Value terrain = settings.writeConfiguration();
    OpenWorldTerrainSettings loaded;
    loaded.readConfiguration(terrain);
    check(loaded.worldGenesis.enabled &&
              loaded.worldGenesis.seed == 0x12345678u &&
              loaded.worldGenesis.quality == WorldGenerationQuality::High &&
              near(loaded.worldGenesis.chunkSizeMeters, 256.0f) &&
              loaded.worldGenesis.enabledStages ==
                  static_cast<WorldGenerationStageMask>(0x7Fu),
          "OpenWorld terrainConfiguration worldGenesis codec");
    check(loaded.surfaceFormation.enabled &&
              near(loaded.surfaceFormation.organicMatterRate, 0.8f) &&
              near(loaded.surfaceFormation.materialTint[2], 0.6f),
          "OpenWorld terrainConfiguration surfaceFormation codec");
    const WorldGenerationConfig converted =
        settings.toWorldGenerationConfig();
    check(converted.genesis.enabled &&
              near(converted.bounds.getMax().x, 4096.0f) &&
              near(converted.bounds.getMin().x, -4096.0f) &&
              near(converted.waterLevelMeters, 0.0f, 1.0e-3f) &&
              converted.genesis.enabledStages ==
                  static_cast<WorldGenerationStageMask>(0x7Fu) &&
              converted.surfaceFormation.enabled,
          "OpenWorld settings convert to world generation config");
    OpenWorldTerrainSettings isolated;
    isolated.worldGenesis.enabled = true;
    isolated.worldGenesis.seed = 99u;
    check(settings.worldGenesis.seed == 0x12345678u &&
              loaded.worldGenesis.seed == 0x12345678u,
          "scene-local world genesis settings isolation");
}

void testChunkSamplingAndSurface() {
    const WorldGenerationConfig config = makeConfig();
    WorldGenerationCoordinator coordinator;
    WorldGenerationResult result = coordinator.generate(config);
    check(result.success && result.data && result.data->valid,
          "surface/chunk fixture generation succeeds");
    if (!result.success || !result.data) return;
    const WorldGenerationData& d = *result.data;
    check(d.surfaceFormationField && d.surfaceFormationField->valid(),
          "surface formation field valid");
    if (d.surfaceFormationField) {
        SurfaceFormationSample s;
        bool sampled = false;
        bool weightsNormalized = true;
        for (int i = 0; i < 32; ++i) {
            const float x = -220.0f + (i % 8) * 60.0f;
            const float z = -220.0f + (i / 8) * 110.0f;
            if (d.surfaceFormationField->sample(x, z, s) && s.valid) {
                sampled = true;
                float sum = 0.0f;
                for (float w : s.materialWeights) sum += w;
                weightsNormalized =
                    weightsNormalized && near(sum, 1.0f, 1.0e-3f);
                check(finite(s.exposedRock) && finite(s.moisture) &&
                          finite(s.organicMatter) && finite(s.alluvium) &&
                          finite(s.forestSoilPotential) &&
                          finite(s.soilDepthMeters),
                      "surface sample finite");
            }
        }
        check(sampled && weightsNormalized,
              "surface material weights normalized");
        auto coverage = d.surfaceFormationField->substrateCoverage();
        float coverageSum = 0.0f;
        for (float c : coverage) coverageSum += c;
        check(near(coverageSum, 1.0f, 1.0e-3f),
              "substrate coverage normalized");
        check(!d.surfaceFormationField->sample(
                  std::numeric_limits<float>::quiet_NaN(), 0.0f, s),
              "surface non-finite sample rejected");
        SurfaceFormationField copy = *d.surfaceFormationField;
        const float x = 32.0f, z = -16.0f;
        SurfaceFormationSample before, after;
        check(copy.sample(x, z, before) && before.valid,
              "surface copy sample before");
        check(copy.rebuildRegion(x - 80.0f, z - 80.0f, x + 80.0f,
                                 z + 80.0f),
              "surface regional rebuild succeeds");
        check(copy.sample(x, z, after) && after.valid &&
                  near(before.moisture, after.moisture, 1.0e-6f) &&
                  near(before.organicMatter, after.organicMatter, 1.0e-6f) &&
                  near(before.substrate == after.substrate ? 1.0f : 0.0f,
                       1.0f),
              "surface rebuild matches full build in region");
        check(!copy.rebuildRegion(1000.0f, 1000.0f, 2000.0f, 2000.0f) &&
                  !copy.rebuildRegion(std::numeric_limits<float>::quiet_NaN(),
                                      0.0f, 1.0f, 1.0f),
              "surface invalid region rejected");
        SurfaceFormationField withoutHydro(
            d.environmentField, {}, d.erosionField, d.climateField,
            config.bounds, config.waterLevelMeters,
            config.surfaceFormation);
        check(withoutHydro.valid(), "surface without hydrology valid");
        SurfaceFormationSample withHydroSample, withoutHydroSample;
        const bool aOk = d.surfaceFormationField->sample(-180.0f, -180.0f,
                                                         withHydroSample);
        const bool bOk = withoutHydro.sample(-180.0f, -180.0f,
                                             withoutHydroSample);
        check(aOk && bOk &&
                  (std::fabs(withHydroSample.moisture -
                             withoutHydroSample.moisture) > 1.0e-5f ||
                   std::fabs(withHydroSample.alluvium -
                             withoutHydroSample.alluvium) > 1.0e-5f),
              "surface formation consumes hydrology/climate inputs");
    }

    WorldGenerationChunkGrid grid(config.bounds,
                                  config.genesis.chunkSizeMeters);
    check(grid.valid() && grid.chunkCountX() == 4 &&
              grid.chunkCountZ() == 4 && grid.chunkCount() == 16,
          "chunk grid partitions 512m into 4x4");
    WorldGenerationRegion chunk;
    check(grid.chunkBounds(0, 0, chunk) &&
              near(chunk.minX, -256.0f) && near(chunk.maxX, -128.0f) &&
              near(chunk.minZ, -256.0f) && near(chunk.maxZ, -128.0f),
          "chunk bounds deterministic");
    check(!grid.chunkBounds(4, 0, chunk) &&
              !grid.chunkBounds(-1, 0, chunk),
          "out-of-range chunk bounds rejected");
    std::size_t index = 999;
    check(grid.chunkIndexAt(-250.0f, -250.0f, index) && index == 0u &&
              grid.chunkIndexAt(250.0f, 250.0f, index) && index == 15u,
          "chunk index mapping");
    BoundingBox shifted(glm::vec3(-1024.0f, -128.0f, 1024.0f),
                        glm::vec3(-512.0f, 512.0f, 1536.0f));
    WorldGenerationChunkGrid shiftedGrid(shifted, 256.0f);
    check(shiftedGrid.valid() && shiftedGrid.chunkCountX() == 2 &&
              shiftedGrid.chunkIndexAt(-800.0f, 1300.0f, index) &&
              index == 2u,
          "negative/large coordinates chunk indexing");

    std::vector<WorldGenerationChunkSample> a, b;
    check(WorldChunkSampler::sampleChunk(d, grid, 0, 0, 8, 8, a) &&
              a.size() == 64u,
          "chunk sampler emits requested grid");
    std::vector<WorldGenerationChunkSample> c;
    check(WorldChunkSampler::sampleChunk(d, grid, 1, 0, 8, 8, c) &&
              c.size() == 64u,
          "adjacent chunk sampling");
    bool boundaryContinuous = true;
    for (int iz = 0; iz < 8; ++iz) {
        const WorldGenerationChunkSample& left = a[static_cast<std::size_t>(iz) * 8u + 7u];
        const WorldGenerationChunkSample& right = c[static_cast<std::size_t>(iz) * 8u];
        boundaryContinuous = boundaryContinuous &&
            near(left.x, right.x, 1.0e-3f) && near(left.z, right.z, 1.0e-3f) &&
            near(left.elevationMeters, right.elevationMeters, 0.2f) &&
            near(left.soilMoisture, right.soilMoisture, 0.08f) &&
            near(left.temperatureC, right.temperatureC, 0.5f);
    }
    check(boundaryContinuous, "adjacent chunk boundary continuity");
    std::vector<WorldGenerationChunkSample> first, reverse;
    check(WorldChunkSampler::sampleChunk(d, grid, 0, 0, 8, 8, first) &&
              WorldChunkSampler::sampleChunk(d, grid, 0, 0, 8, 8, reverse) &&
              first.size() == reverse.size(),
          "same chunk resampling");
    bool same = first.size() == reverse.size();
    for (std::size_t i = 0; i < first.size() && same; ++i) {
        same = first[i].x == reverse[i].x && first[i].z == reverse[i].z &&
               first[i].elevationMeters == reverse[i].elevationMeters &&
               first[i].canopyCoverage == reverse[i].canopyCoverage &&
               first[i].soilMoisture == reverse[i].soilMoisture;
    }
    check(same, "chunk sampling deterministic independent of order");

    // Regional derived-field regeneration preserves outside values and flags
    // regional stage outputs.
    WorldGenerationRegion region;
    region.minX = -128.0f;
    region.maxX = 0.0f;
    region.minZ = -128.0f;
    region.maxZ = 0.0f;
    SurfaceFormationSample beforeOut, beforeIn;
    check(d.surfaceFormationField->sample(220.0f, 220.0f, beforeOut) &&
              d.surfaceFormationField->sample(-64.0f, -64.0f, beforeIn),
          "regional baseline samples");
    WorldGenerationResult regional =
        coordinator.regenerateRegion(config, region, result.data);
    check(regional.success && regional.data &&
              regional.data->manifest.lastRegion.size() > 3,
          "regional regeneration succeeds");
    if (regional.success && regional.data) {
        SurfaceFormationSample afterOut, afterIn;
        check(regional.data->surfaceFormationField->sample(220.0f, 220.0f,
                                                           afterOut) &&
                  regional.data->surfaceFormationField->sample(-64.0f, -64.0f,
                                                               afterIn),
              "regional output samples");
        check(near(beforeOut.moisture, afterOut.moisture, 1.0e-6f) &&
                  near(beforeOut.organicMatter, afterOut.organicMatter,
                       1.0e-6f),
              "regional rebuild preserves outside region");
        check(near(beforeIn.moisture, afterIn.moisture, 1.0e-6f) &&
                  near(beforeIn.organicMatter, afterIn.organicMatter,
                       1.0e-6f),
              "regional rebuild matches full build inside region");
        const WorldGenerationManifest& m = regional.data->manifest;
        check(m.rebuiltStages ==
                  (worldGenerationStageBit(
                       WorldGenerationStage::SurfaceFormation) |
                   worldGenerationStageBit(
                       WorldGenerationStage::Ecosystems)) &&
                  m.stages[static_cast<std::size_t>(
                      WorldGenerationStage::SurfaceFormation)].regional &&
                  m.stages[static_cast<std::size_t>(
                      WorldGenerationStage::Ecosystems)].regional,
              "regional manifest flags regional stages");
    }
    WorldGenerationRegion badRegion;
    badRegion.minX = 5000.0f;
    badRegion.maxX = 6000.0f;
    badRegion.minZ = 5000.0f;
    badRegion.maxZ = 6000.0f;
    check(!coordinator.regenerateRegion(config, badRegion, result.data).success,
          "regional regeneration rejects out-of-bounds region");
    check(!coordinator.regenerateRegion(config, region, nullptr).success,
          "regional regeneration requires previous data");
}

void testIntegrationAndRecovery() {
    WorldGenerationCoordinator coordinator;
    const WorldGenerationConfig config = makeConfig();
    WorldGenerationResult full = coordinator.generate(config);
    check(full.success && full.data && full.data->valid,
          "full world generation succeeds");
    if (!full.success || !full.data) {
        std::cerr << "  generation error: " << full.error << std::endl;
        return;
    }
    const WorldGenerationData& d = *full.data;
    const WorldGenerationManifest& m = d.manifest;
    check(d.baseHeightSurface && d.baseDistanceSurface &&
              d.finalHeightSurface && d.finalDistanceSurface,
          "terrain surfaces generated");
    check(d.geologicalSurface && d.geologicalSurface->valid(),
          "geological formation wrapper generated");
    check(d.environmentField && d.environmentField->valid() &&
              d.environmentField->climateField() &&
              d.environmentField->hydrologyField(),
          "environment field with attached climate/hydrology");
    check(d.climateField && d.climateField->valid(),
          "climate field generated");
    check(d.hydrologyField && d.hydrologyField->valid() &&
              d.preErosionHydrology && d.preErosionHydrology->valid(),
          "hydrology field and pre-erosion hydrology generated");
    check(d.erosionField && d.erosionField->valid() &&
              d.erodedSurface && d.erodedSurface->valid(),
          "erosion field and evolved surface generated");
    check(d.surfaceFormationField && d.surfaceFormationField->valid(),
          "surface formation field generated");
    check(d.ecosystemField && d.ecosystemField->valid(),
          "ecosystem field generated");
    check(d.vegetationDensityField && d.vegetationDensityField->valid(),
          "vegetation density field generated");
    check(!d.linearFeatures && !d.roadSurface,
          "no linear network without configured features");
    check(d.environmentPreparation.valid &&
              finite(d.environmentPreparation.seasonPosition) &&
              d.environmentPreparation.materialTint[0] > 0.0f,
          "environment preparation generated");
    check(m.valid && m.complete() &&
              m.enabledStages == kAllWorldGenerationStagesMask &&
              m.completedStages == kAllWorldGenerationStagesMask &&
              m.rebuiltStages == kAllWorldGenerationStagesMask &&
              m.reusedStages == 0u,
          "manifest complete with all stages rebuilt");
    check(m.compatible(kWorldGenerationAlgorithmVersion) &&
              !m.compatible("incompatible-version"),
          "manifest algorithm compatibility");
    bool stageStatuses = true;
    bool outputIdsValid = true;
    for (int i = 0; i < static_cast<int>(kWorldGenerationStageCount); ++i) {
        const auto stage = static_cast<WorldGenerationStage>(i);
        const auto* r = m.stageResult(stage);
        stageStatuses = stageStatuses && r &&
            r->status == WorldGenerationStageStatus::Completed &&
            r->configHash ==
                WorldGenerationCoordinator::stageConfigHash(
                    WorldGenerationCoordinator::effectiveConfig(config), stage);
        outputIdsValid = outputIdsValid && r && r->outputId != 0u;
    }
    check(stageStatuses, "all manifest stages completed with config hashes");
    check(outputIdsValid, "manifest stage output identifiers populated");
    const geojson::Value manifestJson = m.toJson();
    WorldGenerationManifest parsed;
    parsed.fromJson(manifestJson);
    check(parsed.valid && parsed.complete() &&
              parsed.worldId == m.worldId &&
              parsed.configHash == m.configHash &&
              parsed.seed == m.seed &&
              parsed.algorithmVersion == m.algorithmVersion &&
              parsed.enabledStages == m.enabledStages &&
              parsed.completedStages == m.completedStages &&
              parsed.rebuiltStages == m.rebuiltStages,
          "manifest JSON round trip");
    check(parsed.stages[5].outputId == m.stages[5].outputId &&
              parsed.stages[5].configHash == m.stages[5].configHash &&
              parsed.stages[5].status == m.stages[5].status,
          "manifest stage round trip");
    check(documentJsonString(m.toJson()).size() < 4096u,
          "manifest JSON compact");
    check(m.toJson().find("octree") == nullptr,
          "manifest does not serialize octree/runtime state");

    // Determinism and parallel execution.
    WorldGenerationResult second = coordinator.generate(config);
    check(second.success && second.data &&
              second.data->manifest.worldId == m.worldId &&
              documentJsonString(second.data->manifest.toJson()) ==
                  documentJsonString(m.toJson()) &&
              near(static_cast<float>(digestData(*second.data)),
                   static_cast<float>(digestData(d)), 1.0e-4f),
          "identical seed/config reproduces manifest and samples");
    auto future1 = std::async(std::launch::async, [&]() {
        WorldGenerationCoordinator c;
        return c.generate(config);
    });
    auto future2 = std::async(std::launch::async, [&]() {
        WorldGenerationCoordinator c;
        return c.generate(config);
    });
    WorldGenerationResult parallel1 = future1.get();
    WorldGenerationResult parallel2 = future2.get();
    check(parallel1.success && parallel2.success &&
              parallel1.data && parallel2.data &&
              parallel1.data->manifest.worldId ==
                  parallel2.data->manifest.worldId &&
              near(static_cast<float>(digestData(*parallel1.data)),
                   static_cast<float>(digestData(*parallel2.data)), 1.0e-4f),
          "parallel generation deterministic");

    // Release layout integrity checks.
    bool finiteSamples = true;
    for (int iz = -4; iz <= 4; ++iz) {
        for (int ix = -4; ix <= 4; ++ix) {
            const float x = ix * 45.0f;
            const float z = iz * 45.0f;
            EnvironmentFieldSample env;
            HydrologySample h;
            SurfaceFormationSample sf;
            EcosystemSample eco;
            EcosystemSpeciesSample tree;
            VegetationDensitySample v;
            finiteSamples = finiteSamples &&
                d.environmentField->sample(x, z, env) &&
                d.hydrologyField->sample(x, z, h) &&
                d.surfaceFormationField->sample(x, z, sf) &&
                d.ecosystemField->sample(x, z, eco) &&
                d.ecosystemField->sampleTreeFamily(x, z, 0, tree) &&
                d.vegetationDensityField && d.vegetationDensityField->valid() &&
                d.vegetationDensityField->sampleProfile(x, z, 0, v) &&
                finite(env.elevationMeters) && finite(env.moisture) &&
                finite(h.waterProximity) && finite(sf.moisture) &&
                finite(eco.canopyCoverage) && finite(eco.soilMoisture) &&
                finite(eco.speciesDiversity) && finite(tree.density) &&
                finite(v.density) && eco.successionStage !=
                    EcosystemSuccessionStage::Count;
        }
    }
    check(finiteSamples, "staged integration samples finite and valid");

    // Hydrological coherence: watershed ids and downstream continuity.
    HydrologySample hSample;
    check(d.hydrologyField->sample(0.0f, 0.0f, hSample) &&
              finite(hSample.flowAccumulation) &&
              finite(hSample.watershedId),
          "hydrology watershed/flow samples finite");
    std::vector<glm::vec2> downstream;
    bool reachedBoundary = false;
    check(d.hydrologyField->traceDownstream(0.0f, 0.0f, 64, downstream,
                                            &reachedBoundary) &&
              downstream.size() <= 65u,
          "hydrology downstream trace coherent");

    // Erosion integration and original terrain preservation.
    bool erosionChanged = false;
    glm::vec2 changedMin, changedMax;
    const bool hasChanged = d.erosionField->changedBounds(changedMin,
                                                          changedMax);
    check(hasChanged && d.erosionField->changedCellCount() > 0,
          "erosion changes cells");
    check(d.erosionField->memoryBytes() > 0 &&
              d.erosionField->sedimentAccountingError() <= 1.0e-2,
          "erosion accounting bounded");
    for (int i = 0; i < 32 && !erosionChanged; ++i) {
        const float x = -220.0f + (i % 8) * 60.0f;
        const float z = -220.0f + (i / 8) * 110.0f;
        const float orig = d.erosionField->originalHeightAt(x, z);
        const float eroded = d.erosionField->erodedHeightAt(x, z);
        erosionChanged = std::fabs(orig - eroded) > 1.0e-5f;
    }
    check(erosionChanged, "erosion produces evolved height differences");
    bool originalPreserved = true;
    if (d.geologicalSurface && d.erosionField->cellCount() > 0) {
        ErosionSample cell;
        const glm::vec3 emin = d.erosionField->bounds().getMin();
        const float x0 = emin.x;
        const float z0 = emin.z;
        originalPreserved = d.erosionField->sampleCell(0, cell) &&
            near(cell.initialHeightMeters,
                 d.geologicalSurface->getHeightAt(x0, z0), 0.25f) &&
            near(d.erodedSurface->getHeightAt(x0, z0),
                 d.erosionField->erodedHeightAt(x0, z0), 0.05f);
    }
    check(originalPreserved,
          "erosion retains original geological terrain separately");

    // Climate -> hydrology sensitivity.
    WorldGenerationConfig dry = config;
    dry.climate.precipitationMmPerYear = 120.0f;
    dry.climate.precipitationIntensity = 0.25f;
    dry.climate.regionalMoisture = 0.12f;
    WorldGenerationResult dryResult = coordinator.generate(dry, full.data);
    check(dryResult.success && dryResult.data &&
              dryResult.data->hydrologyField &&
              dryResult.data->manifest.stages[static_cast<std::size_t>(
                  WorldGenerationStage::Foundation)].status ==
                  WorldGenerationStageStatus::Reused &&
              dryResult.data->manifest.stages[static_cast<std::size_t>(
                  WorldGenerationStage::Climate)].status ==
                  WorldGenerationStageStatus::Completed,
          "climate change rebuilds climate/hydrology and reuses geology");
    if (dryResult.success && dryResult.data) {
        bool hydroDiff = false;
        for (int i = 0; i < 64 && !hydroDiff; ++i) {
            const float x = -220.0f + (i % 8) * 60.0f;
            const float z = -220.0f + (i / 8) * 16.0f;
            HydrologySample a, b;
            if (d.hydrologyField->sample(x, z, a) &&
                dryResult.data->hydrologyField->sample(x, z, b)) {
                hydroDiff = std::fabs(a.runoffPotential - b.runoffPotential) >
                                1.0e-4f ||
                            std::fabs(a.hydrologyMoisture -
                                      b.hydrologyMoisture) > 1.0e-4f;
            }
        }
        check(hydroDiff, "climate precipitation drives hydrology response");
    }

    // Erosion recalculate policy off keeps pre-erosion hydrology.
    WorldGenerationConfig noRecalc = config;
    noRecalc.erosion.iterations = 1;
    noRecalc.erosion.recalculateHydrology = false;
    WorldGenerationResult noRecalcResult = coordinator.generate(noRecalc);
    check(noRecalcResult.success && noRecalcResult.data &&
              noRecalcResult.data->hydrologyField ==
                  noRecalcResult.data->preErosionHydrology,
          "erosion recalculateHydrology=off reuses pre-erosion hydrology");

    // Restoration of original terrain with prefix Foundation..Hydrology only.
    WorldGenerationConfig prefix = config;
    prefix.genesis.enabledStages = static_cast<WorldGenerationStageMask>(0x0Fu);
    WorldGenerationResult prefixResult = coordinator.generate(prefix);
    check(prefixResult.success && prefixResult.data &&
              prefixResult.data->finalHeightSurface &&
              !prefixResult.data->erodedSurface &&
              !prefixResult.data->ecosystemField,
          "prefix stages generate without erosion/ecosystem");
    if (prefixResult.success && prefixResult.data &&
        prefixResult.data->finalHeightSurface && d.geologicalSurface) {
        check(near(prefixResult.data->finalHeightSurface->getHeightAt(0.0f,
                                                                       0.0f),
                   d.geologicalSurface->getHeightAt(0.0f, 0.0f), 1.0e-4f),
              "disabling erosion restores original generated terrain");
    }

    // Selective reuse and invalidation through coordinator.
    WorldGenerationResult reused = coordinator.generate(config, full.data);
    check(reused.success && reused.data &&
              reused.data->manifest.rebuiltStages == 0u &&
              reused.data->manifest.reusedStages ==
                  kAllWorldGenerationStagesMask &&
              reused.data->manifest.completedStages ==
                  kAllWorldGenerationStagesMask,
          "unchanged config reuses all stages");
    check(reused.data && reused.data->baseHeightSurface ==
                             d.baseHeightSurface &&
              reused.data->ecosystemField == d.ecosystemField &&
              reused.data->environmentField == d.environmentField,
          "reused stages share immutable cached outputs");

    WorldGenerationResult forced = coordinator.regenerateStages(
        config, worldGenerationStageBit(WorldGenerationStage::Climate),
        full.data);
    check(forced.success && forced.data &&
              forced.data->manifest.rebuiltStages ==
                  static_cast<WorldGenerationStageMask>(0x1FCu) &&
              (forced.data->manifest.reusedStages &
               (worldGenerationStageBit(WorldGenerationStage::Foundation) |
                worldGenerationStageBit(
                    WorldGenerationStage::GeologicalStructure))) ==
                  (worldGenerationStageBit(WorldGenerationStage::Foundation) |
                   worldGenerationStageBit(
                       WorldGenerationStage::GeologicalStructure)),
          "forced climate regeneration reuses foundation/geology");

    WorldGenerationConfig vegetation = config;
    vegetation.vegetationDensity.globalDensity = 0.45f;
    WorldGenerationResult vegResult = coordinator.generate(vegetation,
                                                            full.data);
    check(vegResult.success && vegResult.data &&
              vegResult.data->manifest.rebuiltStages ==
                  worldGenerationStageBit(
                      WorldGenerationStage::EnvironmentPreparation) &&
              (vegResult.data->manifest.reusedStages &
               (kAllWorldGenerationStagesMask &
                ~worldGenerationStageBit(
                    WorldGenerationStage::EnvironmentPreparation))) ==
                  (kAllWorldGenerationStagesMask &
                   ~worldGenerationStageBit(
                       WorldGenerationStage::EnvironmentPreparation)) &&
              vegResult.data->ecosystemField == d.ecosystemField,
          "vegetation density changes only environment preparation");

    WorldGenerationConfig appearance = config;
    appearance.surfaceFormation.materialTint = {0.8f, 0.2f, 0.3f};
    WorldGenerationResult appearanceResult =
        coordinator.generate(appearance, full.data);
    check(appearanceResult.success && appearanceResult.data &&
              appearanceResult.data->manifest.rebuiltStages == 0u &&
              appearanceResult.data->manifest.reusedStages ==
                  kAllWorldGenerationStagesMask &&
              appearanceResult.data->ecosystemField == d.ecosystemField &&
              near(appearanceResult.data->environmentPreparation
                       .materialTint[0],
                   0.8f),
          "material appearance updates presentation without ecosystem rebuild");
    check(appearanceResult.data &&
              appearanceResult.data->manifest.worldId != m.worldId,
          "material appearance still changes world identity/config hash");

    WorldGenerationConfig erosionCfg = config;
    erosionCfg.erosion.iterations = 4;
    WorldGenerationResult erosionResult =
        coordinator.generate(erosionCfg, full.data);
    check(erosionResult.success && erosionResult.data &&
              erosionResult.data->manifest.rebuiltStages ==
                  static_cast<WorldGenerationStageMask>(0x1F0u) &&
              erosionResult.data->geologicalSurface == d.geologicalSurface,
          "erosion parameter change rebuilds erosion dependents only");

    // Surface formation -> ecosystem feedback (explicit Stage F -> G input).
    if (d.environmentField && d.surfaceFormationField) {
        EcosystemConfig ecoConfig = config.ecosystem;
        ecoConfig.sanitize();
        EcosystemField withSurface(d.environmentField, ecoConfig,
                                   defaultEcosystemSpeciesProfiles(),
                                   d.surfaceFormationField.get());
        EcosystemField withoutSurface(d.environmentField, ecoConfig,
                                      defaultEcosystemSpeciesProfiles());
        check(withSurface.valid() && withoutSurface.valid(),
              "ecosystem with/without surface input valid");
        bool surfaceFeedback = false;
        for (int i = 0; i < 32 && !surfaceFeedback; ++i) {
            const float x = -220.0f + (i % 8) * 60.0f;
            const float z = -220.0f + (i / 8) * 110.0f;
            EcosystemSample a, b;
            if (withSurface.sample(x, z, a) && withoutSurface.sample(x, z, b)) {
                surfaceFeedback = std::fabs(a.canopyCoverage -
                                            b.canopyCoverage) > 1.0e-5f ||
                                  std::fabs(a.soilMoisture - b.soilMoisture) >
                                      1.0e-5f ||
                                  std::fabs(a.grassCoverage -
                                            b.grassCoverage) > 1.0e-5f;
            }
        }
        check(surfaceFeedback, "surface formation feeds ecosystem suitability");
    }

    // Linear features: authored preservation + terrain-aware route resolution.
    WorldGenerationConfig linear = config;
    LinearFeature authored;
    authored.id = 501;
    authored.name = "Authored Road";
    authored.type = LinearFeatureType::RuralRoad;
    authored.controlPoints.push_back(
        LinearFeatureControlPoint{glm::vec3(-170.0f, 0.0f, 120.0f)});
    authored.controlPoints.push_back(
        LinearFeatureControlPoint{glm::vec3(-60.0f, 0.0f, 150.0f)});
    authored.sanitize();
    linear.linearFeatures.features.push_back(authored);
    LinearRouteRequest request;
    request.id = 601;
    request.name = "Procedural Route";
    request.type = LinearFeatureType::DirtTrack;
    request.start = glm::vec2(-120.0f, -120.0f);
    request.end = glm::vec2(140.0f, 80.0f);
    request.gridStepMeters = 32.0f;
    request.searchPaddingMeters = 160.0f;
    request.hardMaxSlope = 2.0f;
    request.hardMaxGrade = 1.5f;
    request.hardMinElevationAboveWater = -0.2f;
    request.sanitize();
    linear.linearFeatures.routeRequests.push_back(request);
    linear.linearFeatures.terrainModificationEnabled = true;
    WorldGenerationResult linearResult =
        coordinator.generate(linear, full.data);
    check(linearResult.success && linearResult.data &&
              linearResult.data->linearFeatures &&
              linearResult.data->linearFeatures->valid(),
          "terrain-aware route/linear network generation succeeds");
    if (linearResult.success && linearResult.data &&
        linearResult.data->linearFeatures) {
        const auto& network = *linearResult.data->linearFeatures;
        check(network.featureCount() >= 1u,
              "authored linear feature preserved in network");
        bool authoredFound = false;
        for (std::size_t i = 0; i < network.featureCount(); ++i) {
            const LinearFeature* f = network.featureAt(i);
            if (f && f->name == "Authored Road") authoredFound = true;
        }
        check(authoredFound, "authored linear feature name preserved");
        bool routeFound = false;
        for (std::size_t i = 0; i < network.featureCount(); ++i) {
            const LinearFeature* f = network.featureAt(i);
            if (f && (f->name == "Procedural Route" || f->generated))
                routeFound = true;
        }
        check(routeFound, "terrain-aware route request resolved into feature");
        check(linearResult.data->roadSurface &&
                  linearResult.data->roadSurface->valid(),
              "road-modified conservative terrain surface generated");
        check(linearResult.data->linearFeatures.get() == &network &&
                  linearResult.data->manifest.stages[static_cast<std::size_t>(
                      WorldGenerationStage::LinearFeatures)].status ==
                      WorldGenerationStageStatus::Completed,
              "linear feature stage manifest completed");
    }

    // Cancellation safety: previous data remains unchanged in cache.
    WorldGenerationCache cache;
    cache.publishResult(full);
    const std::shared_ptr<const WorldGenerationData> cachedBefore = cache.data();
    check(cachedBefore && cache.hasData(),
          "cache publishes successful world data");
    std::atomic<bool> cancel{false};
    WorldGenerationResult cancelled = coordinator.generate(
        config, nullptr, &cancel,
        [&](const WorldGenerationProgress& progress) {
            if (progress.completedStages &
                worldGenerationStageBit(WorldGenerationStage::Foundation))
                cancel.store(true);
        });
    check(cancelled.cancelled && !cancelled.success && !cancelled.data &&
              cancelled.progress.cancelled,
          "cooperative cancellation returns no partial data");
    cache.publishResult(cancelled);
    check(cache.data() == cachedBefore &&
              cache.progress().cancelled,
          "cancelled generation keeps previous cached world active");
    cache.requestCancel();
    check(cache.cancelRequested(), "cache cancel flag observable");
    cache.clearCancel();
    check(!cache.cancelRequested(), "cache cancel flag cleared");

    // Missing prerequisite/failure leaves no partial result and keeps cache.
    WorldGenerationConfig missing = config;
    missing.genesis.enabledStages =
        worldGenerationStageBit(WorldGenerationStage::Hydrology);
    WorldGenerationResult missingResult = coordinator.generate(missing);
    check(!missingResult.success && !missingResult.data &&
              missingResult.progress.failed &&
              missingResult.error.find("requires") != std::string::npos,
          "generation fails safely on missing prerequisite");
    cache.publishResult(missingResult);
    check(cache.data() == cachedBefore,
          "failed stage generation keeps previous cached world");
    WorldGenerationConfig emptyStages = config;
    emptyStages.genesis.enabledStages = 0u;
    check(!coordinator.generate(emptyStages).success,
          "empty stage mask rejected safely");
    WorldGenerationConfig zero = config;
    zero.genesis.enabledStages = 0u;

    // Stage-build failure: invalid Foundation bounds return no partial data,
    // mark failed stage, keep previous cached world, and recover on retry.
    WorldGenerationConfig badBounds = config;
    badBounds.bounds = BoundingBox(glm::vec3(20.0f, 100.0f, 20.0f),
                                   glm::vec3(10.0f, -100.0f, 10.0f));
    WorldGenerationResult boundsFailure =
        coordinator.generate(badBounds, cache.data());
    check(!boundsFailure.success && !boundsFailure.data &&
              boundsFailure.progress.failed &&
              boundsFailure.progress.failedStages ==
                  worldGenerationStageBit(WorldGenerationStage::Foundation) &&
              boundsFailure.error.find("Foundation") != std::string::npos,
          "failed Foundation stage reports failure without partial data");
    cache.publishResult(boundsFailure);
    check(cache.data() == cachedBefore,
          "failed stage keeps previous cached world active");

    // Repeated regeneration after cancellation/failure succeeds deterministically.
    WorldGenerationResult retry = coordinator.generate(config, cache.data());
    check(retry.success && retry.data &&
              retry.data->manifest.worldId == m.worldId &&
              retry.data->manifest.rebuiltStages == 0u,
          "repeated regeneration after recovery reuses valid cache");

    // Fibonacci generator path.
    WorldGenerationConfig fib = makeConfig(true);
    WorldGenerationResult fibResult = coordinator.generate(fib);
    check(fibResult.success && fibResult.data &&
              fibResult.data->valid &&
              fibResult.data->manifest.complete() &&
              fibResult.data->finalHeightSurface &&
              finite(fibResult.data->finalHeightSurface->getHeightAt(0.0f,
                                                                    0.0f)),
          "Fibonacci Curves world generation succeeds");

    // Dependency cycle configured on coordinator fails safely.
    WorldGenerationDependencyGraph cyclic;
    cyclic.clear();
    cyclic.addDependency(WorldGenerationStage::Foundation,
                         WorldGenerationStage::GeologicalStructure);
    cyclic.addDependency(WorldGenerationStage::GeologicalStructure,
                         WorldGenerationStage::Foundation);
    WorldGenerationCoordinator cyclicCoordinator(cyclic);
    WorldGenerationConfig cyclicConfig = config;
    cyclicConfig.genesis.enabledStages =
        worldGenerationStageBit(WorldGenerationStage::Foundation) |
        worldGenerationStageBit(WorldGenerationStage::GeologicalStructure);
    WorldGenerationResult cyclicResult =
        cyclicCoordinator.generate(cyclicConfig);
    check(!cyclicResult.success && !cyclicResult.data &&
              cyclicResult.progress.failed &&
              cyclicResult.error.find("cycle") != std::string::npos,
          "coordinator rejects cyclic dependency graph");
}

} // namespace

int main() {
    testStagesAndGraph();
    testConfigAndIdentity();
    testChunkSamplingAndSurface();
    testIntegrationAndRecovery();
    if (failures == 0) {
        std::cout << "PASS: " << checks << " checks, 0 failures" << std::endl;
        return 0;
    }
    std::cerr << "FAIL: " << failures << " failures out of " << checks
              << " checks" << std::endl;
    return 1;
}
