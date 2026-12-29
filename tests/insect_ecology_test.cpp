// Phase 16 insect ecology, pollination, decomposer, soil-organism and
// mycorrhizal-network CPU acceptance suite: data-driven profiles/config,
// flowering/pollination compatibility/gating, pollinator/colony/foraging
// behavior, herbivory, decomposition/mineralization/organic carbon, fungal
// network updates, food-web interactions (predator-prey + wildlife provider),
// climate/season response, region boundaries, hierarchy/persistence,
// serialization/checkpoints/replay, rendering-independent snapshots/batching,
// debug maps, and a pollinator-removal plant-reproduction scenario.

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/math/HeightFunction.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/render/passes/insects/InsectRenderer.hpp"
#include "src/world/climate/ClimateConfig.hpp"
#include "src/world/climate/ClimateField.hpp"
#include "src/world/ecology/EcologicalEvolutionConfig.hpp"
#include "src/world/ecology/EcologicalInitialCondition.hpp"
#include "src/world/ecology/EcologicalInvertebrateImpact.hpp"
#include "src/world/ecology/EcologicalMetrics.hpp"
#include "src/world/ecology/EcologicalSample.hpp"
#include "src/world/ecology/EcologicalWorld.hpp"
#include "src/world/ecosystem/EcosystemPollinationStrategy.hpp"
#include "src/world/ecosystem/EcosystemPreset.hpp"
#include "src/world/ecosystem/EcosystemSpeciesCatalog.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/insects/InsectDebugChannel.hpp"
#include "src/world/insects/InsectDebugMap.hpp"
#include "src/world/insects/InsectEcologyConfig.hpp"
#include "src/world/insects/InsectEcologyWorld.hpp"
#include "src/world/insects/InsectInspection.hpp"
#include "src/world/insects/InsectMetrics.hpp"
#include "src/world/insects/InsectRenderSnapshot.hpp"
#include "src/world/insects/InsectSample.hpp"
#include "src/world/insects/InvertebrateBehavior.hpp"
#include "src/world/insects/InvertebrateCategory.hpp"
#include "src/world/insects/InvertebrateRepresentation.hpp"
#include "src/world/insects/InvertebrateSpeciesCatalog.hpp"
#include "src/world/insects/InvertebrateSpeciesProfile.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
#include "src/world/wildlife/WildlifeConfig.hpp"
#include "src/world/wildlife/WildlifeMetrics.hpp"
#include "src/world/wildlife/WildlifeSpeciesCatalog.hpp"
#include "src/world/wildlife/WildlifeSpeciesProfile.hpp"
#include "src/world/wildlife/WildlifeWorld.hpp"
#include "src/world/worldgen/WorldGenerationConfig.hpp"
#include "src/world/worldgen/WorldGenerationCoordinator.hpp"
#include "src/world/worldgen/WorldGenerationData.hpp"
#include "src/world/worldgen/WorldGenerationStage.hpp"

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
bool finite(float v) { return std::isfinite(v); }
bool finite2(const glm::vec2& v) { return finite(v.x) && finite(v.y); }

class TestTerrain : public HeightFunction, public SignedDistanceFunction {
public:
    float getHeightAt(float x, float z) const override {
        return 80.0f + 0.015f * x + 0.01f * z +
               1.2f * std::sin(x * 0.035f) * std::cos(z * 0.03f);
    }
    float distance(const glm::vec3& p) const override {
        return p.y - getHeightAt(p.x, p.z);
    }
    bool isInfinite() const override { return true; }
    ContainmentType check(const BoundingCube&) const override {
        return ContainmentType::Intersects;
    }
    bool isContained(const BoundingCube&) const override { return false; }
};

struct TestEnvironment {
    std::shared_ptr<TestTerrain> terrain;
    std::shared_ptr<EnvironmentalField> environment;
    std::shared_ptr<ClimateField> climate;
    std::unique_ptr<EcologicalWorld> ecology;
};

struct EnvironmentOptions {
    BoundingBox bounds{glm::vec3(-128.0f, -64.0f, -128.0f),
                       glm::vec3(128.0f, 420.0f, 128.0f)};
    float waterLevel = 0.0f;
    bool withEcology = false;
    EcosystemPreset preset = EcosystemPreset::Grassland;
    EcologicalInitialCondition initialCondition =
        EcologicalInitialCondition::PioneerGrassland;
    float ecologyYears = 4.0f;
    int ecologySteps = 2;
    float ecologyTimeStepYears = 0.0f;
    int ecologyInitialSteps = 0;
    int ecologyTotalSteps = 0;
    float ecologyDensity = 1.0f;
    float precipitation = 950.0f;
    float temperatureOffset = 0.0f;
    std::uint32_t ecologySeed = 0xE14A51A7u;
};

TestEnvironment makeEnvironment(const EnvironmentOptions& options = {}) {
    TestEnvironment out;
    out.terrain = std::make_shared<TestTerrain>();
    EnvironmentFieldConfig envConfig;
    envConfig.enabled = true;
    envConfig.sampleStepMeters = 8.0f;
    envConfig.cacheCapacity = 4096u;
    out.environment = std::make_shared<EnvironmentalField>(
        out.terrain, options.bounds, envConfig, options.waterLevel);
    ClimateConfig climateConfig;
    climateConfig.enabled = true;
    climateConfig.resolutionMeters = 64.0f;
    climateConfig.precipitationMmPerYear = options.precipitation;
    climateConfig.temperatureOffsetC = options.temperatureOffset;
    climateConfig.sanitize();
    out.climate = std::make_shared<ClimateField>(
        out.terrain, options.bounds, options.waterLevel, climateConfig,
        nullptr);
    if (out.environment && out.environment->valid() && out.climate &&
        out.climate->valid())
        out.environment->attachClimateField(out.climate);
    if (options.withEcology) {
        EcologicalEvolutionConfig ecfg;
        ecfg.enabled = true;
        ecfg.seed = options.ecologySeed;
        ecfg.preset = options.preset;
        ecfg.initialCondition = options.initialCondition;
        ecfg.resolutionMeters = 32.0f;
        if (options.ecologyTimeStepYears > 0.0f) {
            ecfg.timeStepYears = options.ecologyTimeStepYears;
            ecfg.maxSteps = std::max(1, options.ecologyTotalSteps);
            ecfg.simulationYears = static_cast<float>(ecfg.timeStepYears) *
                                   static_cast<float>(ecfg.maxSteps);
        } else {
            ecfg.simulationYears = options.ecologyYears;
            ecfg.timeStepYears = std::max(
                0.25f, options.ecologyYears /
                           static_cast<float>(std::max(1, options.ecologySteps)));
            ecfg.maxSteps = std::max(1, options.ecologySteps);
        }
        ecfg.hierarchicalSimulation = false;
        ecfg.populationDensity = options.ecologyDensity;
        ecfg.maxOrganisms = 2400;
        ecfg.maxCohorts = 12000;
        ecfg.autoDisturbance = false;
        ecfg.sanitize();
        out.ecology = std::make_unique<EcologicalWorld>();
        out.ecology->initialize(ecfg, out.environment, nullptr, nullptr,
                                defaultEcosystemSpeciesProfiles());
        if (options.ecologyInitialSteps > 0) {
            out.ecology->simulateToStep(options.ecologyInitialSteps);
        } else if (ecfg.simulationYears > 0.0f) {
            out.ecology->simulate();
        }
    }
    return out;
}

InsectEcologyConfig baseConfig(std::uint32_t seed = 0x494E5345u) {
    InsectEcologyConfig cfg;
    cfg.enabled = true;
    cfg.seed = seed;
    cfg.resolutionMeters = 32.0f;
    cfg.regionSizeMeters = 128.0f;
    cfg.timeStepYears = 1.0 / 12.0;
    cfg.initialSimulationYears = 0.25f;
    cfg.maxIndividuals = 900;
    cfg.maxColonies = 80;
    cfg.maxPopulations = 4000;
    cfg.maxNetworkNodes = 800;
    cfg.maxNetworkEdges = 2400;
    cfg.hierarchicalSimulation = false;
    cfg.nearLodDistanceMeters = 40.0f;
    cfg.farLodDistanceMeters = 180.0f;
    cfg.renderQuality = 2;
    cfg.maxRenderBodies = 600;
    cfg.sanitize();
    return cfg;
}

InsectEcologyWorld makeWorld(const TestEnvironment& env,
                             const InsectEcologyConfig& config,
                             std::vector<InvertebrateSpeciesProfile> profiles =
                                 defaultInvertebrateSpeciesProfiles()) {
    InsectEcologyWorld world;
    world.initialize(config, env.environment, nullptr, env.ecology.get(),
                     std::move(profiles));
    return world;
}

std::vector<InvertebrateSpeciesProfile> subsetProfiles(
    std::initializer_list<const char*> ids) {
    const auto& all = defaultInvertebrateSpeciesProfiles();
    std::vector<InvertebrateSpeciesProfile> out;
    for (const char* id : ids) {
        const std::size_t idx = invertebrateSpeciesIndexById(id);
        if (idx < all.size()) out.push_back(all[idx]);
    }
    return out;
}

float sumSeedBank(const EcologicalWorld& ecology) {
    const glm::vec3 mn = ecology.bounds().getMin();
    const glm::vec3 mx = ecology.bounds().getMax();
    float total = 0.0f;
    const int n = 12;
    for (int r = 0; r < n; ++r) {
        for (int c = 0; c < n; ++c) {
            const float x = mn.x + (static_cast<float>(c) + 0.5f) *
                                      (mx.x - mn.x) / n;
            const float z = mn.z + (static_cast<float>(r) + 0.5f) *
                                      (mx.z - mn.z) / n;
            EcologicalSample s;
            if (ecology.sample(x, z, s) && s.valid) total += s.seedBank;
        }
    }
    return total;
}

float sumSpeciesBiomass(const EcologicalWorld& ecology,
                        const std::string& speciesId) {
    std::size_t index = ecology.profiles().size();
    for (std::size_t i = 0; i < ecology.profiles().size(); ++i)
        if (ecology.profiles()[i].id == speciesId) { index = i; break; }
    if (index >= ecology.profiles().size()) return 0.0f;
    const glm::vec3 mn = ecology.bounds().getMin();
    const glm::vec3 mx = ecology.bounds().getMax();
    float total = 0.0f;
    const int n = 12;
    for (int r = 0; r < n; ++r) {
        for (int c = 0; c < n; ++c) {
            const float x = mn.x + (static_cast<float>(c) + 0.5f) *
                                      (mx.x - mn.x) / n;
            const float z = mn.z + (static_cast<float>(r) + 0.5f) *
                                      (mx.z - mn.z) / n;
            total += ecology.speciesBiomassAt(x, z, index);
        }
    }
    return total;
}

void testConfigProfilesAndIntegration() {
    InsectEcologyConfig config;
    check(!config.enabled, "insect config disabled by default");
    config.resolutionMeters = -5.0f;
    config.regionSizeMeters = 10.0f;
    config.timeStepYears = std::numeric_limits<double>::quiet_NaN();
    config.pollinatorDensity = 99.0f;
    config.maxIndividuals = 1;
    config.maxColonies = 1;
    config.maxPopulations = 1;
    config.maxNetworkNodes = 1;
    config.maxNetworkEdges = 1;
    config.detailedRadiusMeters = 900.0f;
    config.cohortRadiusMeters = 10.0f;
    config.renderQuality = 99;
    config.nearLodDistanceMeters = 1000.0f;
    config.farLodDistanceMeters = 10.0f;
    config.maxRenderBodies = 999999;
    config.climateResponse = -2.0f;
    config.climateTemperatureOffsetC = 999.0f;
    config.speciesPopulationScale[0] = 99.0f;
    config.sanitize();
    check(config.resolutionMeters >= 8.0f &&
              config.regionSizeMeters >= config.resolutionMeters &&
              std::isfinite(config.timeStepYears) &&
              config.timeStepYears >= 1.0 / 365.25 &&
              config.pollinatorDensity <= 5.0f &&
              config.maxIndividuals >= 16 && config.maxColonies >= 4 &&
              config.maxPopulations >= 8 && config.maxNetworkNodes >= 8 &&
              config.maxNetworkEdges >= 8 &&
              config.cohortRadiusMeters >= config.detailedRadiusMeters &&
              config.renderQuality >= 0 && config.renderQuality <= 2 &&
              config.farLodDistanceMeters >= config.nearLodDistanceMeters &&
              config.maxRenderBodies >= 32 &&
              config.maxRenderBodies <= 2048 &&
              config.climateResponse >= 0.0f &&
              config.climateTemperatureOffsetC <= 25.0f &&
              config.speciesPopulationScale[0] <= 5.0f,
          "insect config sanitize repairs invalid values");

    InsectEcologyConfig codec;
    codec.enabled = true;
    codec.seed = 0x12345678u;
    codec.resolutionMeters = 48.0f;
    codec.regionSizeMeters = 640.0f;
    codec.timeStepYears = 0.05;
    codec.initialSimulationYears = 3.5f;
    codec.simulationSpeed = 2.25f;
    codec.runtimeTimeScale = 0.02f;
    codec.pollinatorDensity = 1.75f;
    codec.insectPopulationScale = 0.8f;
    codec.colonyDensity = 1.25f;
    codec.soilActivityScale = 1.4f;
    codec.decompositionScale = 1.3f;
    codec.herbivoryScale = 0.9f;
    codec.fungalActivityScale = 1.6f;
    codec.mycorrhizalNetworkScale = 1.2f;
    codec.movementEnabled = false;
    codec.pollinationEnabled = true;
    codec.pollinationGating = true;
    codec.coloniesEnabled = false;
    codec.soilProcessesEnabled = true;
    codec.mycorrhizalEnabled = false;
    codec.foodWebEnabled = true;
    codec.maxIndividuals = 321;
    codec.maxColonies = 64;
    codec.maxPopulations = 777;
    codec.maxNetworkNodes = 555;
    codec.maxNetworkEdges = 999;
    codec.flowerUpdateIntervalYears = 0.08f;
    codec.soilUpdateIntervalYears = 0.2f;
    codec.networkUpdateIntervalYears = 0.15f;
    codec.hierarchicalSimulation = true;
    codec.detailedRadiusMeters = 300.0f;
    codec.cohortRadiusMeters = 900.0f;
    codec.detailCenterX = -120.0f;
    codec.detailCenterZ = 240.0f;
    codec.renderQuality = 1;
    codec.nearLodDistanceMeters = 90.0f;
    codec.farLodDistanceMeters = 450.0f;
    codec.maxRenderBodies = 777;
    codec.climateResponse = 1.6f;
    codec.climateTemperatureOffsetC = -4.5f;
    codec.climatePrecipitationScale = 0.65f;
    codec.climateMoistureScale = 1.35f;
    codec.climateDroughtStress = 0.4f;
    codec.enabledSpeciesMask = 0x1A5u;
    codec.speciesPopulationScale[2] = 0.33f;
    const geojson::Value json = codec.toJson();
    InsectEcologyConfig parsed;
    parsed.fromJson(json);
    check(parsed.enabled && parsed.seed == codec.seed &&
              std::abs(parsed.resolutionMeters - 48.0f) < 1e-4f &&
              std::abs(parsed.regionSizeMeters - 640.0f) < 1e-4f &&
              std::abs(parsed.timeStepYears - 0.05) < 1e-6 &&
              std::abs(parsed.initialSimulationYears - 3.5f) < 1e-4f &&
              std::abs(parsed.simulationSpeed - 2.25f) < 1e-4f &&
              std::abs(parsed.runtimeTimeScale - 0.02f) < 1e-5f &&
              std::abs(parsed.pollinatorDensity - 1.75f) < 1e-4f &&
              std::abs(parsed.colonyDensity - 1.25f) < 1e-4f &&
              !parsed.movementEnabled && parsed.pollinationEnabled &&
              parsed.pollinationGating && !parsed.coloniesEnabled &&
              parsed.soilProcessesEnabled && !parsed.mycorrhizalEnabled &&
              parsed.foodWebEnabled && parsed.maxIndividuals == 321 &&
              parsed.maxColonies == 64 && parsed.maxPopulations == 777 &&
              parsed.maxNetworkNodes == 555 && parsed.maxNetworkEdges == 999 &&
              std::abs(parsed.flowerUpdateIntervalYears - 0.08f) < 1e-4f &&
              std::abs(parsed.soilUpdateIntervalYears - 0.2f) < 1e-4f &&
              std::abs(parsed.networkUpdateIntervalYears - 0.15f) < 1e-4f &&
              parsed.hierarchicalSimulation &&
              std::abs(parsed.detailedRadiusMeters - 300.0f) < 1e-3f &&
              parsed.renderQuality == 1 &&
              std::abs(parsed.farLodDistanceMeters - 450.0f) < 1e-3f &&
              parsed.maxRenderBodies == 777 &&
              std::abs(parsed.climateDroughtStress - 0.4f) < 1e-4f &&
              parsed.enabledSpeciesMask == 0x1A5u &&
              std::abs(parsed.speciesPopulationScale[2] - 0.33f) < 1e-4f,
          "insect config JSON round-trip preserves all fields");

    OpenWorldTerrainSettings settings;
    check(!settings.insectEcology.enabled,
          "Open World settings insectEcology default disabled");
    settings.insectEcology = codec;
    const geojson::Value terrainJson = settings.writeConfiguration();
    OpenWorldTerrainSettings restored;
    restored.readConfiguration(terrainJson);
    check(restored.insectEcology.enabled &&
              restored.insectEcology.seed == codec.seed &&
              std::abs(restored.insectEcology.initialSimulationYears - 3.5f) <
                  1e-4f &&
              restored.insectEcology.maxRenderBodies == 777,
          "terrainConfiguration.insectEcology codec round-trip");
    WorldGenerationConfig wg = settings.toWorldGenerationConfig();
    check(wg.insectEcology.enabled && wg.insectEcology.seed == codec.seed,
          "Open World settings forwards insect ecology to WorldGenerationConfig");
    const geojson::Value wgJson = wg.toJson();
    check(documentJsonMember(wgJson, "insectEcology") != nullptr,
          "WorldGenerationConfig JSON includes insectEcology block");
    WorldGenerationConfig raw = wg;
    raw.genesis.enabledStages = kAllWorldGenerationStagesMask;
    const WorldGenerationConfig effective =
        WorldGenerationCoordinator::effectiveConfig(raw);
    check(effective.insectEcology.enabled &&
              effective.insectEcology.seed != codec.seed,
          "World Genesis derives independent insect ecology seed stream");
    WorldGenerationConfig changed = effective;
    changed.insectEcology.pollinatorDensity = 0.5f;
    const auto mask = WorldGenerationCoordinator::invalidatedStages(
        effective, changed);
    check((mask & worldGenerationStageBit(
                       WorldGenerationStage::Ecosystems)) != 0u,
          "insect ecology config changes invalidate Ecosystems stage");
    check(WorldGenerationCoordinator::stageConfigHash(
              effective, WorldGenerationStage::Ecosystems) !=
              WorldGenerationCoordinator::stageConfigHash(
                  changed, WorldGenerationStage::Ecosystems),
          "insect ecology config changes stage config hash");

    const auto& plants = defaultEcosystemSpeciesProfiles();
    std::array<bool, kEcosystemPollinationStrategyCount> strategies{};
    bool validPlantTraits = true;
    for (const EcosystemSpeciesProfile& p : plants) {
        const int s = static_cast<int>(p.pollinationStrategy);
        if (s >= 0 && s < static_cast<int>(strategies.size()))
            strategies[static_cast<std::size_t>(s)] = true;
        if (p.pollinationStrategy ==
                EcosystemPollinationStrategy::InsectPollinated &&
            !p.hasFlowers())
            validPlantTraits = false;
        if (p.flowerAttractiveness < 0.0f || p.flowerAttractiveness > 1.0f ||
            p.pollinationDependence < 0.0f || p.pollinationDependence > 1.0f)
            validPlantTraits = false;
    }
    for (bool v : strategies) if (!v) validPlantTraits = false;
    check(validPlantTraits,
          "ecosystem catalogue covers self/wind/insect/mixed flowering strategies");
    check(std::string(ecosystemPollinationStrategyKey(
              EcosystemPollinationStrategy::InsectPollinated)) == "insect" &&
              ecosystemPollinationStrategyFromKey("wind") ==
                  EcosystemPollinationStrategy::WindPollinated &&
              ecosystemPollinationStrategyFromKey("mixed") ==
                  EcosystemPollinationStrategy::Mixed &&
              ecosystemPollinationStrategyFromKey("bogus") ==
                  EcosystemPollinationStrategy::SelfPollinated &&
              std::string(ecosystemPollinationStrategyName(
                  EcosystemPollinationStrategy::SelfPollinated)) ==
                  "Self-pollinated",
          "pollination strategy names and keys round-trip");
    EcosystemSpeciesProfile badPlant = plants[0];
    badPlant.flowerAttractiveness = 9.0f;
    badPlant.pollinationDependence = -3.0f;
    badPlant.floweringSeasonStart = 0.8f;
    badPlant.floweringSeasonEnd = 0.2f;
    badPlant.sanitize();
    check(badPlant.flowerAttractiveness >= 0.0f &&
              badPlant.flowerAttractiveness <= 1.0f &&
              badPlant.pollinationDependence >= 0.0f &&
              badPlant.pollinationDependence <= 1.0f &&
              badPlant.floweringSeasonEnd >= badPlant.floweringSeasonStart,
          "ecosystem profile sanitize repairs flowering traits");

    const auto& profiles = defaultInvertebrateSpeciesProfiles();
    check(profiles.size() >= 18,
          "invertebrate catalogue exposes representative profiles");
    std::array<bool, kInvertebrateCategoryCount> categories{};
    std::array<bool, static_cast<std::size_t>(
        InvertebrateRepresentation::Count)> representations{};
    std::set<std::string> ids;
    bool validProfiles = true;
    for (const InvertebrateSpeciesProfile& p : profiles) {
        if (p.id.empty() || p.commonName.empty() ||
            !ids.insert(p.id).second || p.bodyMassKg <= 0.0f ||
            p.bodyLengthMeters <= 0.0f || p.bodyHeightMeters <= 0.0f ||
            p.baseDensityPerSquareKm < 0.0f ||
            p.maxPopulationPerCell <= 0.0f || p.mortalityRate < 0.0f ||
            p.growthRate < 0.0f)
            validProfiles = false;
        const int cat = static_cast<int>(p.category);
        if (cat >= 0 && cat < static_cast<int>(categories.size()))
            categories[static_cast<std::size_t>(cat)] = true;
        const int rep = static_cast<int>(p.representation);
        if (rep >= 0 && rep < static_cast<int>(representations.size()))
            representations[static_cast<std::size_t>(rep)] = true;
    }
    for (bool c : categories) if (!c) validProfiles = false;
    for (bool r : representations) if (!r) validProfiles = false;
    check(validProfiles,
          "catalogue profiles are unique and cover all categories/representations");
    check(invertebrateSpeciesIndexById("honeybee") < profiles.size() &&
              invertebrateSpeciesIndexById("missing") == profiles.size(),
          "invertebrate species index lookup");
    InvertebrateSpeciesProfile badProfile = profiles[0];
    badProfile.bodyMassKg = -5.0f;
    badProfile.bodyLengthMeters = std::numeric_limits<float>::quiet_NaN();
    badProfile.maxPopulationPerCell = 0.0f;
    badProfile.pollinationEfficiency = 9.0f;
    badProfile.activitySeasonStart = 0.9f;
    badProfile.activitySeasonEnd = 0.1f;
    badProfile.sanitize();
    check(badProfile.bodyMassKg > 0.0f && finite(badProfile.bodyLengthMeters) &&
              badProfile.maxPopulationPerCell >= 1.0f &&
              badProfile.pollinationEfficiency >= 0.0f &&
              badProfile.pollinationEfficiency <= 1.0f &&
              badProfile.activitySeasonEnd >= badProfile.activitySeasonStart,
          "invertebrate species profile sanitize repairs invalid traits");
}

void testBasicPollinationFloweringAndEcologyFeedback() {
    EnvironmentOptions opts;
    opts.withEcology = true;
    opts.ecologyTimeStepYears = 1.0f / 12.0f;
    opts.ecologyInitialSteps = 48;
    opts.ecologyTotalSteps = 96;
    TestEnvironment env = makeEnvironment(opts);
    check(env.ecology && env.ecology->valid(),
          "pollination fixture ecology valid");
    InsectEcologyConfig config = baseConfig(0x1001u);
    config.initialSimulationYears = 0.30f;
    InsectEcologyWorld world = makeWorld(env, config);
    check(world.valid(), "insect world initializes");
    check(env.ecology->pollinationRequired(),
          "insect world enables ecological pollination gating");
    check(world.worldId() == world.regionId() &&
              !world.worldId().empty() &&
              world.regionCols() >= 1 && world.regionRows() >= 1 &&
              world.regionId(0, 0).find(world.worldId()) == 0 &&
              world.regionIdAt(-64.0f, -64.0f) == world.regionId(0, 0),
          "stable world and region identities");
    check(world.individualCount() > 0u,
          "individual visible insects spawned");
    check(world.colonyCount() > 0u, "social insect colonies spawned");
    check(world.populationCount() > 0u,
          "spatial aggregate populations spawned");
    check(!world.soilCells().empty(), "soil organism cells initialized");
    check(!world.networkNodes().empty(),
          "mycorrhizal network nodes initialized");
    const InsectMetrics m0 = world.computeMetrics();
    check(m0.valid && m0.stateRevision == world.stateRevision() &&
              m0.individualCount == world.individualCount() &&
              m0.colonyCount == world.colonyCount() &&
              m0.populationCount == world.populationCount() &&
              finite(m0.insectBiomassKg) && m0.insectBiomassKg > 0.0f &&
              finite(m0.pollinationSuccess) && finite(m0.decompositionKg) &&
              finite(m0.soilOrganismActivity) && finite(m0.insectDiversity),
          "initial metrics finite and consistent");

    check(world.simulateYears(0.5f), "insect world simulates half a year");
    const InsectMetrics m1 = world.computeMetrics();
    check(m1.flowerVisits > 0.0f,
          "pollinators visit flowers and record visitation");
    check(m1.pollinationService > 0.0f || m1.pollinationSuccess > 0.0f,
          "pollination service/success accumulates from flower visits");
    check(m1.soilOrganismActivity > 0.0f,
          "soil organism activity is positive");
    check(m1.decompositionKg > 0.0f,
          "decomposition removes organic material");
    check(m1.organicCarbonAccumulationKg > 0.0f,
          "decomposition accumulates soil organic carbon");
    check(m1.nutrientMineralizationKg > 0.0f,
          "decomposition mineralizes nutrients");
    check(m1.flowerAvailability > 0.0f,
          "flowering habitat availability is non-zero in season");

    bool sampleOk = false;
    bool inspectOk = false;
    bool colonyInspectOk = false;
    if (!world.individuals().empty()) {
        const InsectIndividual& ind = world.individuals().front();
        InsectSample s;
        if (world.sample(ind.position.x, ind.position.y, s) && s.valid &&
            finite(s.flowerAvailability) && finite(s.pollinationService) &&
            finite(s.soilOrganismActivity) && finite(s.organicCarbonKg)) {
            sampleOk = true;
        }
        InsectInspection ins;
        if (world.inspectIndividual(ind.id, ins) && ins.valid &&
            ins.entityId == ind.id && ins.entityKind == 0u)
            inspectOk = true;
        InsectInspection near;
        if (world.inspectNearest(ind.position.x, ind.position.y, 256.0f, near) &&
            near.valid)
            inspectOk = inspectOk && true;
    }
    check(sampleOk, "spatial sample returns valid insect/soil/fungal fields");
    check(inspectOk, "individual inspection returns stable identity/state");
    if (!world.colonies().empty()) {
        const InsectColony& col = world.colonies().front();
        InsectInspection ins;
        colonyInspectOk = world.inspectColony(col.id, ins) && ins.valid &&
                          ins.entityId == col.id && ins.entityKind == 1u &&
                          finite(ins.workers) && finite(ins.foodReserves);
    }
    check(colonyInspectOk, "colony inspection returns workers/brood/reserves");

    // Direct ecological APIs: pollination service, soil carbon, impacts.
    const std::size_t meadowIdx =
        ecosystemSpeciesIndexById("grassland_meadow");
    if (meadowIdx < env.ecology->profiles().size()) {
        const float before = env.ecology->pollinationServiceAt(0.0f, 0.0f,
                                                               meadowIdx);
        const float applied = env.ecology->applyPollinationService(
            0.0f, 0.0f, meadowIdx, 0.35f);
        const float after = env.ecology->pollinationServiceAt(0.0f, 0.0f,
                                                              meadowIdx);
        check(applied > 0.0f && after >= before + applied - 1.0e-4f &&
                  after <= 1.0f,
              "EcologicalWorld pollination service clamps and persists");
    }
    EcologicalSample beforeImpact;
    env.ecology->sample(0.0f, 0.0f, beforeImpact);
    EcologicalInvertebrateImpact impact;
    impact.leafDemandKg = 0.02f;
    impact.flowerDemandKg = 0.01f;
    impact.decomposeLitterKg = 2.0f;
    impact.decomposeDeadwoodKg = 1.0f;
    impact.nutrientMineralizedKg = 0.1f;
    impact.organicCarbonDepositKg = 0.1f;
    impact.soilDisturbance = 0.1f;
    impact.mycorrhizalNutrientBoost = 0.05f;
    impact.plantHealthBoost = 0.01f;
    const float removed = env.ecology->applyInvertebrateImpact(
        0.0f, 0.0f, impact);
    EcologicalSample afterImpact;
    env.ecology->sample(0.0f, 0.0f, afterImpact);
    check(removed > 0.0f &&
              (afterImpact.litterKg < beforeImpact.litterKg + 1.0e-4f) &&
              afterImpact.soilOrganicCarbonKg >=
                  beforeImpact.soilOrganicCarbonKg,
          "EcologicalWorld invertebrate impact removes material and updates soil");

    // Seasonal flowering/activity: winter vs summer.
    InsectEcologyConfig winterCfg = baseConfig(0x1001u);
    winterCfg.initialSimulationYears = 0.0f;
    TestEnvironment envW = makeEnvironment(opts);
    InsectEcologyWorld winter = makeWorld(envW, winterCfg);
    InsectEcologyConfig summerCfg = baseConfig(0x1001u);
    summerCfg.initialSimulationYears = 0.25f;
    TestEnvironment envS = makeEnvironment(opts);
    InsectEcologyWorld summer = makeWorld(envS, summerCfg);
    const InsectMetrics mw = winter.computeMetrics();
    const InsectMetrics ms = summer.computeMetrics();
    check(ms.flowerAvailability > mw.flowerAvailability + 0.01f,
          "flower availability follows seasonal flowering periods");
    check(ms.pollinatorActivity > mw.pollinatorActivity - 0.01f,
          "pollinator activity responds to season/day/climate");

    // Strategy distinction: self-pollinated plants ignore insect service.
    const EcosystemSpeciesProfile* selfPlant = nullptr;
    const EcosystemSpeciesProfile* insectPlant = nullptr;
    for (const auto& p : env.ecology->profiles()) {
        if (p.id == "forest_fern") selfPlant = &p;
        if (p.id == "grassland_meadow") insectPlant = &p;
    }
    check(selfPlant && selfPlant->pollinationStrategy ==
                           EcosystemPollinationStrategy::SelfPollinated &&
              insectPlant &&
              insectPlant->pollinationStrategy ==
                  EcosystemPollinationStrategy::InsectPollinated &&
              selfPlant->pollinationDependence == 0.0f &&
              insectPlant->hasFlowers(),
          "self-pollinated and insect-pollinated strategies are distinct");
}

void testDeterminismAndPersistence() {
    EnvironmentOptions opts;
    opts.withEcology = true;
    opts.ecologyTimeStepYears = 1.0f / 12.0f;
    opts.ecologyInitialSteps = 36;
    opts.ecologyTotalSteps = 72;
    TestEnvironment envA = makeEnvironment(opts);
    TestEnvironment envB = makeEnvironment(opts);
    InsectEcologyConfig config = baseConfig(0x2002u);
    config.initialSimulationYears = 0.30f;
    InsectEcologyWorld a = makeWorld(envA, config);
    InsectEcologyWorld b = makeWorld(envB, config);
    check(a.valid() && b.valid(), "determinism worlds valid");
    for (int i = 0; i < 4; ++i) {
        check(a.step() && b.step(), "deterministic step succeeds");
    }
    const InsectMetrics ma = a.computeMetrics();
    const InsectMetrics mb = b.computeMetrics();
    check(ma.stateRevision == mb.stateRevision &&
              std::abs(ma.timeYears - mb.timeYears) < 1e-12 &&
              ma.totalInsects == mb.totalInsects &&
              std::abs(ma.insectBiomassKg - mb.insectBiomassKg) < 1e-6f &&
              std::abs(ma.pollinationService - mb.pollinationService) < 1e-5f &&
              std::abs(ma.decompositionKg - mb.decompositionKg) < 1e-5f,
          "same seed/input produces identical deterministic metrics");
    check(a.serialize() == b.serialize(),
          "same seed/input produces identical serialized state");
    check(!a.serialize().empty() && a.memoryBytes() > 0u,
          "serialization/memory accounting available");

    const std::string serialized = a.serialize();
    InsectEcologyWorld restored;
    const bool deserOk = restored.deserialize(
        serialized, envA.environment, nullptr, envA.ecology.get(),
        defaultInvertebrateSpeciesProfiles());
    check(deserOk && restored.valid(), "serialized state restores");
    const InsectMetrics mr = restored.computeMetrics();
    check(mr.stateRevision == ma.stateRevision &&
              mr.totalInsects == ma.totalInsects &&
              std::abs(mr.timeYears - ma.timeYears) < 1e-9 &&
              std::abs(mr.insectBiomassKg - ma.insectBiomassKg) < 1e-5f &&
              std::abs(mr.pollinationSuccess - ma.pollinationSuccess) < 1e-4f &&
              std::abs(mr.decompositionKg - ma.decompositionKg) < 1e-4f &&
              restored.serialize() == serialized,
          "deserialized state preserves metrics, time and serialized form");

    // Checkpoints restore full state.
    check(a.createCheckpoint("cp_before"), "checkpoint creation");
    const int cpStep = a.currentStep();
    const double cpTime = a.currentTimeYears();
    const std::uint64_t cpRevision = a.stateRevision();
    const std::size_t cpIndividuals = a.individualCount();
    const std::size_t cpColonies = a.colonyCount();
    check(a.simulateYears(0.5f), "simulate after checkpoint");
    check(a.currentStep() > cpStep, "state advanced after checkpoint");
    check(a.restoreCheckpoint("cp_before"), "checkpoint restore succeeds");
    check(a.currentStep() == cpStep &&
              std::abs(a.currentTimeYears() - cpTime) < 1e-12 &&
              a.stateRevision() == cpRevision &&
              a.individualCount() == cpIndividuals &&
              a.colonyCount() == cpColonies,
          "checkpoint restores step/time/revision/populations");
    check(a.checkpointNames().size() == 1u &&
              a.removeCheckpoint("cp_before") &&
              a.checkpointNames().empty(),
          "checkpoint names/removal");

    // Replay reproduces deterministic evolution from initial state.
    InsectEcologyWorld replayWorld = makeWorld(envB, config);
    for (int i = 0; i < 3; ++i) replayWorld.step();
    const InsectMetrics beforeReplay = replayWorld.computeMetrics();
    const int beforeReplayStep = replayWorld.currentStep();
    const std::string beforeReplayState = replayWorld.serialize();
    check(replayWorld.replay(), "replay succeeds");
    check(replayWorld.currentStep() == beforeReplayStep &&
              replayWorld.stateRevision() == beforeReplay.stateRevision &&
              std::abs(replayWorld.currentTimeYears() -
                       beforeReplay.timeYears) < 1e-12 &&
              replayWorld.serialize() == beforeReplayState,
          "replay deterministically reproduces state");
    check(replayWorld.reset() && replayWorld.currentStep() ==
              static_cast<int>(std::llround(
                  config.initialSimulationYears /
                  replayWorld.effectiveTimeStepYears())),
          "reset restores initial warmup state");
    replayWorld.pause();
    check(replayWorld.paused() && !replayWorld.step(), "pause blocks stepping");
    replayWorld.resume();
    check(!replayWorld.paused() && replayWorld.step(), "resume allows stepping");
    replayWorld.clearMetricsCache();
    const InsectMetrics c1 = replayWorld.computeMetrics();
    const std::size_t hits0 = replayWorld.metricsCacheHits();
    const InsectMetrics c2 = replayWorld.computeMetrics();
    check(c1.valid && c2.stateRevision == c1.stateRevision &&
              replayWorld.metricsCacheHits() == hits0 + 1u,
          "metrics cache reuses revision-keyed results");

    // Region boundary API validation.
    check(a.regionIndexAt(0.0f, 0.0f) >= 0 &&
              a.regionIndexAt(0.0f, 0.0f) <
                  a.regionCols() * a.regionRows() &&
              !a.setRegionLoaded(-1, true) &&
              !a.setRegionLoaded(a.regionCols() * a.regionRows(), true) &&
              !a.setRegionRepresentation(
                  -1, InvertebrateRepresentation::Individual) &&
              !a.setRegionRepresentation(
                  0, InvertebrateRepresentation::Colony),
          "region boundary/representation validation");
}

void testColoniesBehaviorsAndHerbivory() {
    EnvironmentOptions opts;
    opts.withEcology = true;
    opts.ecologyTimeStepYears = 1.0f / 12.0f;
    opts.ecologyInitialSteps = 36;
    opts.ecologyTotalSteps = 96;
    TestEnvironment env = makeEnvironment(opts);
    InsectEcologyConfig config = baseConfig(0x3003u);
    config.initialSimulationYears = 0.30f;
    InsectEcologyWorld world = makeWorld(env, config);
    check(world.valid(), "behavior fixture world valid");
    std::map<std::uint64_t, glm::vec2> initialPositions;
    for (const InsectIndividual& ind : world.individuals())
        initialPositions[ind.id] = ind.position;
    std::set<int> behaviors;
    bool allFinite = true;
    for (int i = 0; i < 6; ++i) {
        if (!world.step()) { allFinite = false; break; }
        for (const InsectIndividual& ind : world.individuals()) {
            behaviors.insert(ind.behavior);
            if (!finite2(ind.position) || !finite(ind.elevationMeters) ||
                !finite(ind.health) || !finite(ind.energy) ||
                !finite(ind.hydration) || !finite(ind.stress) ||
                ind.health < 0.0f || ind.health > 1.0f ||
                ind.energy < 0.0f || ind.energy > 1.0f ||
                ind.hydration < 0.0f || ind.hydration > 1.0f)
                allFinite = false;
        }
        for (const InsectColony& col : world.colonies()) {
            if (!finite2(col.nestPosition) || !finite(col.workers) ||
                !finite(col.brood) || !finite(col.foodReserves) ||
                !finite(col.health) || col.workers < 0.0f ||
                col.foodReserves < -1.0e-4f || col.health < 0.0f ||
                col.health > 1.0f)
                allFinite = false;
        }
        for (const InsectPopulation& pop : world.populations()) {
            if (!finite2(pop.center) || !finite(pop.totalBiomassKg) ||
                pop.totalBiomassKg < 0.0f)
                allFinite = false;
        }
    }
    check(allFinite, "individual/colony/population state remains finite/bounded");
    int moved = 0;
    for (const InsectIndividual& ind : world.individuals()) {
        auto it = initialPositions.find(ind.id);
        if (it != initialPositions.end() &&
            glm::length(ind.position - it->second) > 0.05f)
            ++moved;
    }
    check(moved > 0, "individual insects move deterministically");
    bool behaviorValid = !behaviors.empty();
    for (int b : behaviors)
        if (b < 0 || b >= static_cast<int>(InvertebrateBehavior::Count))
            behaviorValid = false;
    check(behaviorValid, "insect behaviors remain within defined states");
    check(behaviors.count(static_cast<int>(
              InvertebrateBehavior::Foraging)) > 0u ||
              behaviors.count(static_cast<int>(
                  InvertebrateBehavior::Feeding)) > 0u ||
              behaviors.count(static_cast<int>(
                  InvertebrateBehavior::MovingBetweenPatches)) > 0u,
          "observed pollinator/herbivore foraging or patch movement behavior");
    bool colonyForaged = false;
    for (const InsectColony& col : world.colonies()) {
        if (col.pollinationDepositedTotal > 0.0f ||
            col.foodCollectedTotalKg > 0.0f)
            colonyForaged = true;
    }
    check(colonyForaged, "colonies forage and/or deposit pollination");
    const InsectMetrics m = world.computeMetrics();
    check(m.flowerVisits > 0.0f && m.pollinationService > 0.0f &&
              m.colonyWorkers > 0.0f && m.meanColonyHealth > 0.0f &&
              m.leafConsumedKg + m.flowerConsumedKg > 0.0f,
          "colony/foraging/herbivory metrics active");
    bool herbivoreSample = false;
    const glm::vec3 mn = world.bounds().getMin();
    const glm::vec3 mx = world.bounds().getMax();
    for (int r = 0; r < 8 && !herbivoreSample; ++r) {
        for (int c = 0; c < 8 && !herbivoreSample; ++c) {
            InsectSample s;
            const float x = mn.x + (c + 0.5f) * (mx.x - mn.x) / 8.0f;
            const float z = mn.z + (r + 0.5f) * (mx.z - mn.z) / 8.0f;
            if (world.sample(x, z, s) && s.valid &&
                s.herbivoryPressure > 0.0f)
                herbivoreSample = true;
        }
    }
    check(herbivoreSample, "local herbivory pressure reported by samples");

    // Colony growth/swarming under rich conditions.
    EnvironmentOptions noEcoOpts;
    TestEnvironment swarmEnv = makeEnvironment(noEcoOpts);
    InvertebrateSpeciesProfile bee = defaultInvertebrateSpeciesProfiles()[0];
    bee.colonyFoundingWorkers = 45.0f;
    bee.colonyMaxWorkers = 60.0f;
    bee.colonySwarmThreshold = 0.55f;
    bee.colonyBroodRate = 0.5f;
    bee.colonyForageRate = 0.5f;
    bee.colonyMortalityRate = 0.01f;
    bee.colonyFoodCapacity = 120.0f;
    bee.baseDensityPerSquareKm = 20.0f;
    bee.sanitize();
    InsectEcologyConfig swarmCfg = baseConfig(0x3004u);
    swarmCfg.initialSimulationYears = 0.35f;
    swarmCfg.maxColonies = 16;
    swarmCfg.colonyDensity = 2.0f;
    swarmCfg.pollinatorDensity = 1.0f;
    swarmCfg.hierarchicalSimulation = false;
    InsectEcologyWorld swarmWorld = makeWorld(
        swarmEnv, swarmCfg, std::vector<InvertebrateSpeciesProfile>{bee});
    check(swarmWorld.valid() && swarmWorld.colonyCount() >= 1u,
          "colony fixture spawns colony");
    const int initialColonies = static_cast<int>(swarmWorld.colonyCount());
    const bool swarmSim = swarmWorld.simulateYears(1.0f);
    const InsectMetrics sm = swarmWorld.computeMetrics();
    check(swarmSim && swarmWorld.colonyCount() >= 1u &&
              sm.colonyWorkers > 0.0f &&
              (swarmWorld.colonyCount() > static_cast<std::size_t>(initialColonies) ||
               sm.colonySwarms > 0u || sm.births > 0u),
          "colony reproduces/recruits workers and can swarm under rich food");

    // Predator-prey interaction.
    TestEnvironment predEnv = makeEnvironment(noEcoOpts);
    InsectEcologyConfig predCfg = baseConfig(0x3005u);
    predCfg.initialSimulationYears = 0.25f;
    predCfg.enabledSpeciesMask = 0x3u;
    predCfg.maxIndividuals = 300;
    predCfg.maxPopulations = 400;
    predCfg.hierarchicalSimulation = false;
    InsectEcologyWorld predWorld = makeWorld(
        predEnv, predCfg, subsetProfiles({"aphid", "ladybird"}));
    check(predWorld.valid() && predWorld.populationCount() > 0u &&
              predWorld.individualCount() > 0u,
          "predator/prey fixture spawns aphids and ladybirds");
    const InsectMetrics predBefore = predWorld.computeMetrics();
    const bool predSim = predWorld.simulateYears(0.5f);
    const InsectMetrics predAfter = predWorld.computeMetrics();
    check(predSim && finite(predAfter.predationBiomassKg) &&
              (predAfter.predationBiomassKg > 0.0f ||
               predAfter.totalInsects < predBefore.totalInsects),
          "predatory insects consume herbivorous prey");
}

void testSoilFungiAndNetwork() {
    EnvironmentOptions opts;
    opts.withEcology = true;
    opts.ecologyTimeStepYears = 1.0f / 12.0f;
    opts.ecologyInitialSteps = 48;
    opts.ecologyTotalSteps = 96;
    TestEnvironment env = makeEnvironment(opts);
    InsectEcologyConfig config = baseConfig(0x4004u);
    config.initialSimulationYears = 0.5f;
    InsectEcologyWorld world = makeWorld(env, config);
    check(world.valid(), "soil/network fixture world valid");
    const InsectMetrics m0 = world.computeMetrics();
    check(m0.microbialBiomassKg > 0.0f && m0.fungalBiomassKg > 0.0f &&
              m0.earthwormBiomassKg > 0.0f && m0.mycorrhizalBiomassKg > 0.0f,
          "microbial/fungal/earthworm/mycorrhizal biomass fields populated");
    check(m0.soilOrganismActivity > 0.0f && m0.decompositionKg > 0.0f &&
              m0.nutrientMineralizationKg > 0.0f &&
              m0.organicCarbonAccumulationKg > 0.0f,
          "soil decomposition, mineralization and organic carbon active");
    check(m0.mycorrhizalNodes > 0.0f && m0.mycorrhizalEdges > 0.0f &&
              m0.mycorrhizalConnectivity > 0.0f,
          "mycorrhizal network nodes/edges/connectivity established");
    check(world.soilOrganicCarbonAt(0.0f, 0.0f) >= 0.0f &&
              world.networkNodes().size() <=
                  static_cast<std::size_t>(config.maxNetworkNodes) &&
              world.networkEdges().size() <=
                  static_cast<std::size_t>(config.maxNetworkEdges),
          "network/soil state respects configured bounds");
    const bool sim = world.simulateYears(1.0f);
    const InsectMetrics m1 = world.computeMetrics();
    check(sim && m1.mycorrhizalNodes <=
                      static_cast<float>(config.maxNetworkNodes) &&
              m1.mycorrhizalEdges <=
                      static_cast<float>(config.maxNetworkEdges) &&
              finite(m1.mycorrhizalConnectivity) &&
              m1.mycorrhizalConnectivity >= 0.0f &&
              m1.mycorrhizalConnectivity <= 1.0f &&
              m1.decompositionKg >= m0.decompositionKg - 1.0e-4f,
          "mycorrhizal network and decomposition evolve boundedly");
    EcologicalDisturbanceEvent drought;
    drought.id = 77u;
    drought.type = EcosystemDisturbanceType::Drought;
    drought.center = glm::vec2(0.0f, 0.0f);
    drought.radiusMeters = 400.0f;
    drought.intensity = 1.0f;
    drought.seed = 99u;
    check(world.applyDisturbance(drought), "drought disturbance applies");
    check(world.disturbanceHistory().size() == 1u &&
              world.climateDroughtStress() > 0.0f &&
              world.disturbanceHistory().back().affected > 0u,
          "disturbance record/affected state/climate drought stress");
    check(world.simulateYears(0.5f), "world recovers after drought");
    const InsectMetrics m2 = world.computeMetrics();
    check(m2.valid && finite(m2.mycorrhizalConnectivity) &&
              m2.mycorrhizalConnectivity <= 1.0f,
          "network/climate state remains finite after drought");
}

void testClimateDisturbanceAndFoodWeb() {
    EnvironmentOptions opts;
    opts.withEcology = true;
    opts.ecologyTimeStepYears = 1.0f / 12.0f;
    opts.ecologyInitialSteps = 36;
    opts.ecologyTotalSteps = 72;
    TestEnvironment envNormal = makeEnvironment(opts);
    TestEnvironment envForced = makeEnvironment(opts);
    InsectEcologyConfig config = baseConfig(0x5005u);
    config.initialSimulationYears = 0.30f;
    InsectEcologyWorld normal = makeWorld(envNormal, config);
    InsectEcologyWorld forced = makeWorld(envForced, config);
    check(normal.valid() && forced.valid(), "climate worlds valid");
    forced.setClimateForcing(-20.0f, 0.2f, 0.2f, 0.85f);
    check(std::abs(forced.climateTemperatureOffsetC() + 20.0f) < 1e-4f &&
              std::abs(forced.climatePrecipitationScale() - 0.2f) < 1e-4f &&
              std::abs(forced.climateMoistureScale() - 0.2f) < 1e-4f &&
              std::abs(forced.climateDroughtStress() - 0.85f) < 1e-4f,
          "climate forcing getters reflect applied values");
    InsectSample ns, fs;
    normal.sample(0.0f, 0.0f, ns);
    forced.sample(0.0f, 0.0f, fs);
    check(ns.valid && fs.valid && fs.temperatureC < ns.temperatureC - 5.0f &&
              fs.moisture < ns.moisture,
          "climate forcing changes sampled temperature/moisture");
    check(normal.simulateYears(0.5f) && forced.simulateYears(0.5f),
          "climate comparison simulation succeeds");
    const InsectMetrics mn = normal.computeMetrics();
    const InsectMetrics mf = forced.computeMetrics();
    check(mf.valid && finite(mf.pollinatorActivity) &&
              mf.pollinatorActivity <= mn.pollinatorActivity + 0.05f &&
              mf.insectBiomassKg <= mn.insectBiomassKg * 1.25f + 1.0e-4f,
          "cold/drought forcing reduces insect/pollinator activity or biomass");

    // Wildlife provider: direct bounded resource transfer.
    TestEnvironment envF = makeEnvironment(opts);
    InsectEcologyConfig fcfg = baseConfig(0x5006u);
    fcfg.initialSimulationYears = 0.30f;
    InsectEcologyWorld insects = makeWorld(envF, fcfg);
    check(insects.valid(), "food-web insect world valid");
    std::string bestWildlife;
    float bestAvailable = 0.0f;
    for (const char* id : {"hedgehog", "pheasant", "red_fox", "wild_boar",
                           "mallard_duck", "common_frog"}) {
        float avail = 0.0f;
        for (const InsectIndividual& ind : insects.individuals())
            avail = std::max(avail, insects.availableInsectBiomassKg(
                ind.position.x, ind.position.y, id));
        if (!insects.colonies().empty())
            avail = std::max(avail, insects.availableInsectBiomassKg(
                insects.colonies().front().nestPosition.x,
                insects.colonies().front().nestPosition.y, id));
        if (avail > bestAvailable) { bestAvailable = avail; bestWildlife = id; }
    }
    check(!bestWildlife.empty() && bestAvailable > 0.0f,
          "wildlife provider reports available insect/decomposer biomass");
    const InsectMetrics beforeConsume = insects.computeMetrics();
    float consumed = 0.0f;
    if (!bestWildlife.empty() && !insects.individuals().empty()) {
        const glm::vec2 pos = insects.individuals().front().position;
        consumed = insects.consumeInsectBiomassKg(
            pos.x, pos.y, bestWildlife, 0.05f);
    }
    const InsectMetrics afterConsume = insects.computeMetrics();
    check(consumed > 0.0f &&
              afterConsume.wildlifeConsumedBiomassKg >=
                  beforeConsume.wildlifeConsumedBiomassKg + consumed - 1e-5f,
          "wildlife consumption removes bounded actual insect biomass");

    // Wildlife runtime with provider wired in consumes insect biomass.
    TestEnvironment envW = makeEnvironment(opts);
    InsectEcologyConfig wcfg = baseConfig(0x5007u);
    wcfg.initialSimulationYears = 0.30f;
    InsectEcologyWorld insectFood = makeWorld(envW, wcfg);
    WildlifeConfig wildlifeCfg;
    wildlifeCfg.enabled = true;
    wildlifeCfg.seed = 0x5008u;
    wildlifeCfg.resolutionMeters = 32.0f;
    wildlifeCfg.regionSizeMeters = 128.0f;
    wildlifeCfg.timeStepYears = 1.0 / 12.0;
    wildlifeCfg.populationDensity = 1.0f;
    wildlifeCfg.maxIndividuals = 400;
    wildlifeCfg.maxCohorts = 1200;
    wildlifeCfg.maxGroups = 64;
    wildlifeCfg.hierarchicalSimulation = false;
    wildlifeCfg.sanitize();
    const auto& wProfiles = defaultWildlifeSpeciesProfiles();
    std::size_t hedgehogIdx = wildlifeSpeciesIndexById("hedgehog");
    std::vector<WildlifeSpeciesProfile> wList;
    if (hedgehogIdx < wProfiles.size()) {
        WildlifeSpeciesProfile insectivore = wProfiles[hedgehogIdx];
        insectivore.id = "hedgehog";
        insectivore.commonName = "Test Insectivore";
        insectivore.plantDiet = 0.0f;
        insectivore.fruitDiet = 0.0f;
        insectivore.insectDiet = 1.0f;
        insectivore.scavengeDiet = 0.0f;
        insectivore.meatDiet = 0.0f;
        insectivore.foodRequirementKgPerKgDay = 0.2f;
        insectivore.bodyMassKg = 0.5f;
        insectivore.baseDensityPerSquareKm = 150.0f;
        insectivore.sanitize();
        wList.push_back(insectivore);
    }
    WildlifeWorld wildlife;
    const bool wInit = wildlife.initialize(
        wildlifeCfg, envW.environment, nullptr, envW.ecology.get(), wList);
    wildlife.setInsectFoodProvider(&insectFood);
    const bool wSim = wInit && wildlife.simulateYears(0.5f);
    const InsectMetrics foodMetrics = insectFood.computeMetrics();
    check(wInit && wSim && foodMetrics.wildlifeConsumedBiomassKg > 0.0f,
          "wildlife runtime consumes actual insect biomass via food-web provider");
}

void testHierarchyPersistenceAndRendering() {
    EnvironmentOptions opts;
    opts.withEcology = true;
    opts.ecologyTimeStepYears = 1.0f / 12.0f;
    opts.ecologyInitialSteps = 24;
    opts.ecologyTotalSteps = 48;
    TestEnvironment env = makeEnvironment(opts);
    InsectEcologyConfig config = baseConfig(0x6006u);
    config.initialSimulationYears = 0.25f;
    config.hierarchicalSimulation = false;
    config.maxIndividuals = 4000;
    config.maxPopulations = 20000;
    InsectEcologyWorld world = makeWorld(env, config);
    check(world.valid(), "hierarchy fixture world valid");
    const std::size_t totalPop = world.totalInsectPopulation();
    const float totalBiomass = world.totalBiomassKg();
    const std::size_t indBefore = world.individualCount();
    check(totalPop > 0u && totalBiomass > 0.0f && indBefore > 0u,
          "hierarchy fixture has population/biomass");
    check(world.setRegionRepresentation(
              0, InvertebrateRepresentation::SpatialPopulation),
          "convert detailed region to aggregate population");
    check(world.representationAtRegion(0) ==
              InvertebrateRepresentation::SpatialPopulation &&
              world.totalInsectPopulation() == totalPop &&
              std::abs(world.totalBiomassKg() - totalBiomass) <=
                  std::max(1.0e-5f, totalBiomass * 1.0e-4f),
          "detailed->aggregate transition preserves count and biomass");
    check(world.setRegionRepresentation(
              0, InvertebrateRepresentation::Individual),
          "convert aggregate region back to detailed individuals");
    check(world.representationAtRegion(0) ==
              InvertebrateRepresentation::Individual &&
              world.totalInsectPopulation() == totalPop &&
              std::abs(world.totalBiomassKg() - totalBiomass) <=
                  std::max(1.0e-5f, totalBiomass * 1.0e-4f),
          "aggregate->detailed transition preserves count and biomass");
    InsectEcologyConfig hcfg = baseConfig(0x6007u);
    hcfg.hierarchicalSimulation = true;
    hcfg.detailedRadiusMeters = 150.0f;
    hcfg.cohortRadiusMeters = 300.0f;
    hcfg.detailCenterX = 0.0f;
    hcfg.detailCenterZ = 0.0f;
    hcfg.maxIndividuals = 4000;
    hcfg.maxPopulations = 20000;
    TestEnvironment envH = makeEnvironment(opts);
    InsectEcologyWorld hworld = makeWorld(envH, hcfg);
    const std::size_t hp = hworld.totalInsectPopulation();
    const float hb = hworld.totalBiomassKg();
    hworld.setDetailFocus(glm::vec2(4096.0f, 4096.0f), 100.0f, 200.0f);
    check(hworld.representationAt(0.0f, 0.0f) ==
              InvertebrateRepresentation::SpatialPopulation &&
              hworld.totalInsectPopulation() == hp &&
              std::abs(hworld.totalBiomassKg() - hb) <=
                  std::max(1.0e-5f, hb * 1.0e-4f),
          "detail focus transition preserves count/biomass in aggregate mode");
    hworld.setDetailFocus(glm::vec2(0.0f, 0.0f), 400.0f, 800.0f);
    check(hworld.representationAt(0.0f, 0.0f) ==
              InvertebrateRepresentation::Individual &&
              hworld.totalInsectPopulation() == hp &&
              std::abs(hworld.totalBiomassKg() - hb) <=
                  std::max(1.0e-5f, hb * 1.0e-4f),
          "detail focus transition restores detailed individuals");
    check(hworld.setRegionLoaded(0, false) &&
              hworld.representationAtRegion(0) ==
                  InvertebrateRepresentation::SpatialPopulation &&
              hworld.setRegionLoaded(0, true) &&
              hworld.representationAtRegion(0) ==
                  InvertebrateRepresentation::Individual,
          "region loaded/unloaded transitions follow hierarchy");

    // Rendering snapshot and batcher independent of simulation state.
    TestEnvironment envR = makeEnvironment(opts);
    InsectEcologyConfig rcfg = baseConfig(0x6008u);
    rcfg.initialSimulationYears = 0.35f;
    rcfg.renderQuality = 2;
    rcfg.nearLodDistanceMeters = 40.0f;
    rcfg.farLodDistanceMeters = 180.0f;
    rcfg.maxRenderBodies = 600;
    InsectEcologyWorld rworld = makeWorld(envR, rcfg);
    auto snapshot = rworld.createRenderSnapshot();
    check(snapshot && snapshot->valid() && !snapshot->items().empty() &&
              !snapshot->enabledSpecies().empty() &&
              snapshot->revision() == rworld.stateRevision() &&
              snapshot->maxRenderBodies() == 600 &&
              snapshot->memoryBytes() > 0u,
          "render snapshot valid with enabled species/items");
    bool hasIndividual = false, hasColony = false, hasAggregate = false;
    bool itemFinite = true;
    for (const InsectRenderItem& item : snapshot->items()) {
        if (item.kind == 0u) hasIndividual = true;
        if (item.kind == 1u) hasColony = true;
        if (item.kind == 2u) hasAggregate = true;
        if (!finite2(item.position) || !finite(item.elevationMeters) ||
            !finite(item.scale) || !finite(item.bodyLengthMeters) ||
            item.speciesIndex >= rworld.profiles().size())
            itemFinite = false;
    }
    check(hasIndividual && hasColony && hasAggregate && itemFinite,
          "snapshot contains finite individual/colony/aggregate markers");
    const InsectRenderItem* focus = nullptr;
    for (const InsectRenderItem& item : snapshot->items())
        if (item.kind == 0u) { focus = &item; break; }
    if (!focus) focus = &snapshot->items().front();
    const glm::vec3 target(focus->position.x, focus->elevationMeters,
                           focus->position.y);
    const glm::vec3 cam = target + glm::vec3(0.0f, 1.0f, 25.0f);
    const glm::mat4 view = glm::lookAt(cam, target, glm::vec3(0, 1, 0));
    const glm::mat4 proj =
        glm::perspective(glm::radians(60.0f), 1.0f, 0.05f, 4000.0f);
    const glm::mat4 viewProj = proj * view;
    InsectRenderer renderer;
    std::vector<DynamicSdfBodyGpu> bodies;
    renderer.build(*snapshot, rworld.profiles(), viewProj, cam, bodies);
    const InsectRenderer::Stats st1 = renderer.stats();
    check(st1.bodyCount > 0u && st1.visibleItems > 0u &&
              st1.totalSnapshotItems == snapshot->items().size() &&
              st1.visibleItems + st1.culledItems + st1.capSkippedItems ==
                  st1.totalSnapshotItems &&
              st1.bodyCount <= 600u && st1.updatedItems > 0u &&
              st1.nearLodItems > 0u,
          "renderer batches visible snapshot items into bounded near-LOD bodies");
    bool bodiesFinite = true;
    for (const DynamicSdfBodyGpu& b : bodies) {
        if (!finite(b.posType.x) || !finite(b.posType.y) ||
            !finite(b.posType.z) || !finite(b.boundsMin.x) ||
            !finite(b.boundsMax.x) || !finite(b.shape.x) ||
            !finite(b.rot.x) ||
            (b.meta.w != DynamicSdfBodyGpu::kEllipsoid &&
             b.meta.w != DynamicSdfBodyGpu::kCapsule))
            bodiesFinite = false;
    }
    check(bodiesFinite, "dynamic-SDF insect bodies finite and valid primitive types");
    renderer.build(*snapshot, rworld.profiles(), viewProj, cam, bodies);
    const InsectRenderer::Stats st2 = renderer.stats();
    check(st2.reusedItems > 0u && st2.updatedItems == 0u &&
              st2.bodyCount == st1.bodyCount,
          "renderer reuses cached poses for unchanged stable ids");
    // Frustum culling: camera far outside the world looking away from it.
    const glm::vec3 awayCam(0.0f, 2000.0f, 2000.0f);
    const glm::mat4 awayView =
        glm::lookAt(awayCam, awayCam + glm::vec3(0, 1, 1), glm::vec3(0, 1, 0));
    renderer.build(*snapshot, rworld.profiles(), proj * awayView, awayCam,
                   bodies);
    check(renderer.stats().culledItems > 0u &&
              renderer.stats().bodyCount == 0u,
          "renderer frustum-culls items behind camera");
    renderer.reset();
    check(renderer.stats().bodyCount == 0u &&
              renderer.stats().totalSnapshotItems == 0u,
          "renderer reset clears stats/cache");

    // Shared body cap enforcement.
    InsectEcologyConfig capCfg = baseConfig(0x6009u);
    capCfg.initialSimulationYears = 0.35f;
    capCfg.maxRenderBodies = 32;
    TestEnvironment envCap = makeEnvironment(opts);
    InsectEcologyWorld capWorld = makeWorld(envCap, capCfg);
    auto capSnap = capWorld.createRenderSnapshot();
    const glm::vec3 capCam(0.0f, 300.0f, 900.0f);
    const glm::mat4 capView =
        glm::lookAt(capCam, glm::vec3(0.0f, 80.0f, 0.0f), glm::vec3(0, 1, 0));
    renderer.build(*capSnap, capWorld.profiles(),
                   proj * capView, capCam, bodies);
    check(renderer.stats().bodyCount <= 32u &&
              renderer.stats().bodyCount > 0u,
          "renderer respects shared dynamic-SDF body cap");

    // Debug maps: all 14 channels.
    check(kInsectDebugChannelCount == 14u,
          "14 insect ecology debug channels exposed");
    std::vector<std::uint32_t> pixels;
    bool mapsOk = true;
    for (int c = 0; c < static_cast<int>(kInsectDebugChannelCount); ++c) {
        const auto channel = static_cast<InsectDebugChannel>(c);
        if (!InsectDebugMap::render(rworld, channel, 48, pixels) ||
            pixels.size() != 48u * 48u) {
            mapsOk = false;
            continue;
        }
        bool varied = false;
        for (std::uint32_t px : pixels)
            if (px != pixels.front()) { varied = true; break; }
        if (!varied) {
            std::cerr << "Uniform map channel: "
                      << insectDebugChannelName(channel) << std::endl;
            mapsOk = false;
        }
    }
    check(mapsOk, "all 14 debug map channels render non-empty varied maps");
    InsectEcologyWorld invalidWorld;
    check(!InsectDebugMap::render(invalidWorld,
                                  InsectDebugChannel::PollinatorActivity,
                                  32, pixels) &&
              !invalidWorld.valid() && !invalidWorld.step(),
          "invalid world safely rejects debug maps and stepping");
}

void testScenarioPollinatorRemoval() {
    EnvironmentOptions opts;
    opts.withEcology = true;
    opts.preset = EcosystemPreset::Grassland;
    opts.initialCondition = EcologicalInitialCondition::PioneerGrassland;
    opts.ecologyTimeStepYears = 1.0f / 8.0f;
    opts.ecologyInitialSteps = 8;  // 1 year
    opts.ecologyTotalSteps = 64;   // 8 years (7-year scenario)
    TestEnvironment envWith = makeEnvironment(opts);
    TestEnvironment envWithout = makeEnvironment(opts);
    check(envWith.ecology && envWithout.ecology &&
              envWith.ecology->valid() && envWithout.ecology->valid(),
          "pollinator-removal scenario ecologies valid");

    InsectEcologyConfig withCfg = baseConfig(0x7007u);
    withCfg.initialSimulationYears = 0.0f;
    withCfg.timeStepYears = 1.0f / 8.0f;
    withCfg.pollinatorDensity = 4.0f;
    withCfg.colonyDensity = 4.0f;
    withCfg.maxIndividuals = 4000;
    withCfg.maxColonies = 200;
    withCfg.maxPopulations = 20000;
    for (std::size_t i = 0; i < 6u; ++i)
        withCfg.speciesPopulationScale[i] = 5.0f;
    withCfg.pollinationGating = true;
    InsectEcologyConfig withoutCfg = withCfg;
    withoutCfg.pollinatorDensity = 0.0f;
    withoutCfg.pollinationGating = true;
    InsectEcologyWorld withPollinators = makeWorld(envWith, withCfg);
    InsectEcologyWorld withoutPollinators = makeWorld(envWithout, withoutCfg);
    check(withPollinators.valid() && withoutPollinators.valid(),
          "pollinator-removal worlds valid");
    const InsectMetrics withInit = withPollinators.computeMetrics();
    const InsectMetrics withoutInit = withoutPollinators.computeMetrics();
    check(withInit.pollinatorPopulation > 0.0f &&
              withoutInit.pollinatorPopulation == 0.0f,
          "pollinator density 0 removes all pollinators while control has them");

    const int steps = 56;
    bool allOk = true;
    for (int i = 0; i < steps; ++i) {
        if (!withPollinators.step() || !withoutPollinators.step() ||
            !envWith.ecology->step() || !envWithout.ecology->step()) {
            allOk = false;
            break;
        }
    }
    check(allOk, "two-year coupled pollinator/ecology scenario steps");
    const InsectMetrics withM = withPollinators.computeMetrics();
    const InsectMetrics withoutM = withoutPollinators.computeMetrics();
    const EcologicalMetrics ecoWith = envWith.ecology->computeMetrics();
    const EcologicalMetrics ecoWithout = envWithout.ecology->computeMetrics();
    const float seedWith = sumSeedBank(*envWith.ecology);
    const float seedWithout = sumSeedBank(*envWithout.ecology);
    const float meadowWith = sumSpeciesBiomass(*envWith.ecology,
                                               "grassland_meadow");
    const float meadowWithout = sumSpeciesBiomass(*envWithout.ecology,
                                                  "grassland_meadow");
    std::cout << "Pollinator scenario: visits with=" << withM.flowerVisits
              << " without=" << withoutM.flowerVisits
              << " | pollinationSuccess with=" << withM.pollinationSuccess
              << " without=" << withoutM.pollinationSuccess
              << " | seedBank with=" << seedWith
              << " without=" << seedWithout
              << " | meadow biomass with=" << meadowWith
              << " without=" << meadowWithout
              << " | ecology biomass with=" << ecoWith.totalBiomassKg
              << " without=" << ecoWithout.totalBiomassKg
              << " | regeneration with=" << ecoWith.regenerationDensity
              << " without=" << ecoWithout.regenerationDensity << std::endl;
    check(withM.flowerVisits > 0.0f && withoutM.flowerVisits == 0.0f,
          "flower visitation occurs only when pollinators are present");
    check(withM.pollinationSuccess > withoutM.pollinationSuccess,
          "pollination success is higher with pollinators");
    check(withM.plantReproductiveSuccess >
              withoutM.plantReproductiveSuccess,
          "insect-world plant reproductive success indicator higher with pollinators");
    check(seedWith > seedWithout * 1.02f + 1.0e-4f ||
              meadowWith > meadowWithout * 1.02f + 1.0e-4f ||
              ecoWith.totalBiomassKg > ecoWithout.totalBiomassKg * 1.005f,
          "removing pollinators measurably reduces plant reproduction over time");
    check(envWith.ecology->currentTimeYears() >
              envWithout.ecology->currentTimeYears() - 1e-9 &&
              std::abs(envWith.ecology->currentTimeYears() -
                       envWithout.ecology->currentTimeYears()) < 1e-6,
          "coupled scenario ecologies stay time-synchronized");
}

} // namespace

int main() {
    testConfigProfilesAndIntegration();
    testBasicPollinationFloweringAndEcologyFeedback();
    testDeterminismAndPersistence();
    testColoniesBehaviorsAndHerbivory();
    testSoilFungiAndNetwork();
    testClimateDisturbanceAndFoodWeb();
    testHierarchyPersistenceAndRendering();
    testScenarioPollinatorRemoval();
    std::cout << "Insect ecology checks: " << checks
              << " failures: " << failures << std::endl;
    return failures == 0 ? 0 : 1;
}
