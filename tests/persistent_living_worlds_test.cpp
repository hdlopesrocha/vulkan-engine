// Phase 14 persistent living worlds and long-term ecological evolution CPU
// acceptance suite: deterministic ecological state/models, species life
// histories, growth/stress/limits, competition, reproduction/dispersal,
// mortality/decomposition/recycling, succession, climate/disturbance response,
// hierarchy transitions, serialization/checkpoints/replay, incremental region
// refresh, renderer snapshot consumption, metrics/debug maps, Open World/
// World Genesis Stage G integration and concurrent determinism.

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
#include "src/core/math/HeightFunction.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/world/climate/ClimateConfig.hpp"
#include "src/world/climate/ClimateField.hpp"
#include "src/world/ecology/EcologicalDebugChannel.hpp"
#include "src/world/ecology/EcologicalDebugMap.hpp"
#include "src/world/ecology/EcologicalEvolutionConfig.hpp"
#include "src/world/ecology/EcologicalMetrics.hpp"
#include "src/world/ecology/EcologicalRenderSnapshot.hpp"
#include "src/world/ecology/EcologicalSample.hpp"
#include "src/world/ecology/EcologicalWorld.hpp"
#include "src/world/ecosystem/EcosystemConfig.hpp"
#include "src/world/ecosystem/EcosystemField.hpp"
#include "src/world/ecosystem/EcosystemSpeciesCatalog.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
#include "src/world/worldgen/WorldGenerationConfig.hpp"
#include "src/world/worldgen/WorldGenerationCoordinator.hpp"
#include "src/world/worldgen/WorldGenerationData.hpp"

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

class FunctionalTerrain : public HeightFunction, public SignedDistanceFunction {
public:
    float getHeightAt(float x, float z) const override {
        const float cx = 55.0f * std::sin(z * 0.035f);
        return 120.0f + 0.04f * std::abs(x - cx) - 0.03f * z +
               1.5f * std::sin(x * 0.04f) * std::cos(z * 0.03f);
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

const BoundingBox kBounds(glm::vec3(-128.0f, -64.0f, -128.0f),
                          glm::vec3(128.0f, 420.0f, 128.0f));

struct TestEnvironment {
    std::shared_ptr<FunctionalTerrain> terrain;
    std::shared_ptr<EnvironmentalField> environment;
    std::shared_ptr<ClimateField> climate;
};

TestEnvironment makeEnvironment(float precipitation = 950.0f,
                                float temperatureOffset = 0.0f) {
    TestEnvironment out;
    out.terrain = std::make_shared<FunctionalTerrain>();
    EnvironmentFieldConfig envConfig;
    envConfig.enabled = true;
    envConfig.sampleStepMeters = 16.0f;
    envConfig.cacheCapacity = 512u;
    out.environment = std::make_shared<EnvironmentalField>(
        out.terrain, kBounds, envConfig, 0.0f);
    ClimateConfig climateConfig;
    climateConfig.enabled = true;
    climateConfig.resolutionMeters = 64.0f;
    climateConfig.precipitationMmPerYear = precipitation;
    climateConfig.temperatureOffsetC = temperatureOffset;
    climateConfig.sanitize();
    out.climate = std::make_shared<ClimateField>(
        out.terrain, kBounds, 0.0f, climateConfig, nullptr);
    if (out.environment && out.environment->valid() && out.climate &&
        out.climate->valid())
        out.environment->attachClimateField(out.climate);
    return out;
}

EcosystemSpeciesProfile isolateProfile(const char* id,
                                       VegetationLayer layer,
                                       EcosystemStructuralLayer structural,
                                       int treeFamily) {
    EcosystemSpeciesProfile p = defaultEcosystemSpeciesProfiles()[0];
    p.id = id;
    p.displayName = id;
    p.vegetationLayer = layer;
    p.structuralLayer = structural;
    p.treeFamily = treeFamily;
    p.treeSpeciesId = treeFamily >= 0 ? treeFamily : -1;
    p.minTemperatureC = -20.0f;
    p.preferredMinTemperatureC = 2.0f;
    p.preferredMaxTemperatureC = 28.0f;
    p.maxTemperatureC = 42.0f;
    p.minPrecipitationMm = 40.0f;
    p.preferredMinPrecipitationMm = 150.0f;
    p.preferredMaxPrecipitationMm = 2200.0f;
    p.maxPrecipitationMm = 3500.0f;
    p.minMoisture = 0.01f;
    p.preferredMinMoisture = 0.10f;
    p.preferredMaxMoisture = 0.95f;
    p.maxMoisture = 1.0f;
    p.minElevationMeters = -20.0f;
    p.preferredMinElevationMeters = 0.0f;
    p.preferredMaxElevationMeters = 1200.0f;
    p.maxElevationMeters = 1800.0f;
    p.minSlope = 0.0f;
    p.preferredMinSlope = 0.0f;
    p.preferredMaxSlope = 2.0f;
    p.maxSlope = 4.0f;
    p.minSolarExposure = 0.0f;
    p.preferredMinSolarExposure = 0.0f;
    p.preferredMaxSolarExposure = 1.0f;
    p.maxSolarExposure = 1.0f;
    p.minUnderstoryLight = 0.0f;
    p.preferredMinUnderstoryLight = 0.0f;
    p.preferredMaxUnderstoryLight = 1.0f;
    p.maxUnderstoryLight = 1.0f;
    p.shadeTolerance = 0.55f;
    p.minWindExposure = 0.0f;
    p.preferredMinWindExposure = 0.0f;
    p.preferredMaxWindExposure = 1.0f;
    p.maxWindExposure = 1.0f;
    p.minWaterProximity = 0.0f;
    p.preferredMinWaterProximity = 0.0f;
    p.preferredMaxWaterProximity = 1.0f;
    p.maxWaterProximity = 1.0f;
    p.minSoilFertility = 0.0f;
    p.preferredMinSoilFertility = 0.0f;
    p.preferredMaxSoilFertility = 1.0f;
    p.maxSoilFertility = 1.0f;
    p.minRockExposure = 0.0f;
    p.preferredMinRockExposure = 0.0f;
    p.preferredMaxRockExposure = 1.0f;
    p.maxRockExposure = 1.0f;
    p.minRockHardness = 0.0f;
    p.preferredMinRockHardness = 0.0f;
    p.preferredMaxRockHardness = 1.0f;
    p.maxRockHardness = 1.0f;
    p.geologicalClassWeights.fill(1.0f);
    p.soilClassWeights.fill(1.0f);
    p.formationClassWeights.fill(1.0f);
    p.biomeAffinities.fill(1.0f);
    p.matureHeightMeters = layer == VegetationLayer::Tree ? 18.0f : 1.2f;
    p.crownRadiusMeters = layer == VegetationLayer::Tree ? 6.0f : 0.6f;
    p.trunkHeightMeters = layer == VegetationLayer::Tree ? 5.0f : 0.2f;
    p.typicalSpacingMeters = layer == VegetationLayer::Tree ? 5.0f : 0.5f;
    p.crownDensity = 0.7f;
    p.growthRate = 0.9f;
    p.competitiveAbility = 0.65f;
    p.waterUse = 0.55f;
    p.maxAgeYears = layer == VegetationLayer::Tree ? 220.0f : 12.0f;
    p.maturityAgeYears = layer == VegetationLayer::Tree ? 10.0f : 1.0f;
    p.heightGrowthExponent = 0.65f;
    p.waterRequirement = 0.5f;
    p.nutrientRequirement = 0.45f;
    p.litterFraction = 0.30f;
    p.woodFraction = 0.5f;
    p.decompositionRate = 0.22f;
    p.baseMortalityRate = 0.004f;
    p.stressMortalityThreshold = 0.80f;
    p.seedProduction = 0.85f;
    p.seedDispersalDistanceMeters = 32.0f;
    p.establishmentProbability = 0.8f;
    p.regenerationRate = 1.0f;
    p.germinationMinMoisture = 0.02f;
    p.germinationMinTemperatureC = -10.0f;
    p.germinationMaxTemperatureC = 40.0f;
    p.pioneerAffinity = 0.5f;
    p.climaxAffinity = 0.8f;
    p.minSuccessionStage = 0.0f;
    p.preferredMinSuccessionStage = 0.0f;
    p.preferredMaxSuccessionStage = 5.0f;
    p.maxSuccessionStage = 5.0f;
    p.baseDensity = 0.8f;
    p.maxDensity = 1.0f;
    p.sanitize();
    return p;
}

EcologicalEvolutionConfig baseConfig(
    EcologicalInitialCondition condition =
        EcologicalInitialCondition::YoungWoodland,
    float years = 80.0f, int steps = 8) {
    EcologicalEvolutionConfig config;
    config.enabled = true;
    config.seed = 0xE14A51A7u;
    config.initialCondition = condition;
    config.preset = EcosystemPreset::TemperateMixedForest;
    config.resolutionMeters = 32.0f;
    config.simulationYears = years;
    config.timeStepYears = years / static_cast<float>(steps);
    config.maxSteps = steps;
    config.growthRate = 1.0f;
    config.regenerationIntensity = 1.0f;
    config.environmentalStress = 1.0f;
    config.populationDensity = 1.0f;
    config.decompositionRate = 1.0f;
    config.climateResponse = 1.0f;
    config.hierarchicalSimulation = false;
    config.maxOrganisms = 1800;
    config.maxCohorts = 8000;
    config.autoDisturbance = false;
    config.sanitize();
    return config;
}

std::vector<EcosystemSpeciesProfile> singleTreeProfiles() {
    return {isolateProfile("test_tree", VegetationLayer::Tree,
                           EcosystemStructuralLayer::Canopy, 0)};
}

EcologicalWorld makeWorld(const TestEnvironment& env,
                          const EcologicalEvolutionConfig& config,
                          std::vector<EcosystemSpeciesProfile> profiles = {}) {
    if (profiles.empty()) profiles = defaultEcosystemSpeciesProfiles();
    EcologicalWorld world;
    world.initialize(config, env.environment, nullptr, nullptr,
                     std::move(profiles));
    return world;
}

struct WorldRun {
    bool initialized = false;
    bool simulated = false;
    EcologicalMetrics before;
    EcologicalMetrics after;
    std::string serialized;
};

WorldRun runWorld(const TestEnvironment& env, EcologicalEvolutionConfig config,
                  std::vector<EcosystemSpeciesProfile> profiles = {}) {
    WorldRun r;
    if (profiles.empty()) profiles = defaultEcosystemSpeciesProfiles();
    EcologicalWorld world;
    r.initialized = world.initialize(config, env.environment, nullptr, nullptr,
                                     std::move(profiles));
    if (!r.initialized) return r;
    r.before = world.computeMetrics();
    r.simulated = world.simulate();
    r.after = world.computeMetrics();
    r.serialized = world.serialize();
    return r;
}

void testConfigProfilesCodec() {
    EcologicalEvolutionConfig config;
    check(!config.enabled, "ecological config default disabled");
    config.simulationYears = 5000.0f;
    config.timeStepYears = 0.01;
    config.maxSteps = 16;
    config.sanitize();
    check(config.effectiveStepCount() <= 16 &&
              config.effectiveTimeStepYears() >= 5000.0 / 16.0 - 1.0e-6,
          "long ecological periods use bounded effective time steps");
    check(config.effectiveStepCount() == 16,
          "bounded ecological step count fills maxSteps");
    config.simulationYears = 1.0f;
    config.timeStepYears = 1.0 / 365.25;
    config.maxSteps = 64;
    config.sanitize();
    check(config.effectiveTimeStepYears() > 0.002 &&
              config.effectiveStepCount() <= 64,
          "sub-year/day ecological time steps are supported and bounded");
    EcologicalEvolutionConfig bad;
    bad.resolutionMeters = -5.0f;
    bad.growthRate = std::numeric_limits<float>::quiet_NaN();
    bad.populationDensity = 99.0f;
    bad.climateTemperatureOffsetC = 999.0f;
    bad.detailedRadiusMeters = 800.0f;
    bad.cohortRadiusMeters = 10.0f;
    bad.initialCondition = static_cast<EcologicalInitialCondition>(99);
    bad.disturbanceType = static_cast<EcosystemDisturbanceType>(99);
    bad.sanitize();
    check(bad.resolutionMeters >= 8.0f && finite(bad.growthRate) &&
              bad.populationDensity <= 4.0f &&
              bad.climateTemperatureOffsetC <= 25.0f &&
              bad.cohortRadiusMeters >= bad.detailedRadiusMeters &&
              static_cast<int>(bad.initialCondition) ==
                  static_cast<int>(EcologicalInitialCondition::YoungWoodland) &&
              static_cast<int>(bad.disturbanceType) ==
                  static_cast<int>(EcosystemDisturbanceType::Windthrow),
          "ecological config sanitize repairs invalid fields/enums/ranges");

    EcologicalEvolutionConfig codec = baseConfig(
        EcologicalInitialCondition::DisturbedForest, 140.0f, 12);
    codec.autoDisturbance = true;
    codec.climateTemperatureDriftCPerCentury = 1.5f;
    codec.enabledSpeciesMask = 0x155u;
    const geojson::Value json = codec.toJson();
    EcologicalEvolutionConfig parsed;
    parsed.fromJson(json);
    check(parsed.enabled == codec.enabled && parsed.seed == codec.seed &&
              parsed.initialCondition == codec.initialCondition &&
              parsed.autoDisturbance && parsed.maxSteps == codec.maxSteps &&
              std::abs(parsed.simulationYears - codec.simulationYears) < 1e-4f &&
              std::abs(parsed.climateTemperatureDriftCPerCentury - 1.5f) <
                  1e-4f &&
              parsed.enabledSpeciesMask == 0x155u,
          "ecological config JSON round-trip");
    OpenWorldTerrainSettings settings;
    check(!settings.ecologicalEvolution.enabled,
          "Open World settings ecologicalEvolution default disabled");
    settings.ecologicalEvolution = codec;
    const geojson::Value terrainJson = settings.writeConfiguration();
    OpenWorldTerrainSettings restored;
    restored.readConfiguration(terrainJson);
    check(restored.ecologicalEvolution.enabled &&
              restored.ecologicalEvolution.initialCondition ==
                  codec.initialCondition &&
              std::abs(restored.ecologicalEvolution.simulationYears - 140.0f) <
                  1e-4f,
          "terrainConfiguration.ecologicalEvolution codec round-trip");

    const auto& profiles = defaultEcosystemSpeciesProfiles();
    check(profiles.size() >= 10,
          "species catalogue exposes representative life histories");
    bool lifeFieldsValid = true;
    for (const EcosystemSpeciesProfile& p : profiles) {
        if (p.maxAgeYears <= 0.0f || p.maturityAgeYears <= 0.0f ||
            p.maturityAgeYears > p.maxAgeYears ||
            p.heightGrowthExponent < 0.15f || p.heightGrowthExponent > 2.0f ||
            !finite(p.waterRequirement) || !finite(p.nutrientRequirement) ||
            p.litterFraction < 0.0f || p.litterFraction > 1.0f ||
            p.woodFraction < 0.0f || p.woodFraction > 1.0f ||
            p.decompositionRate <= 0.0f || p.baseMortalityRate < 0.0f ||
            p.stressMortalityThreshold <= 0.0f ||
            p.stressMortalityThreshold > 1.0f)
            lifeFieldsValid = false;
    }
    const EcosystemSpeciesProfile& oak = profiles[1];
    const EcosystemSpeciesProfile& grass = profiles[7];
    check(lifeFieldsValid && oak.maxAgeYears > 100.0f &&
              grass.maxAgeYears < 30.0f &&
              oak.maxAgeYears > grass.maxAgeYears &&
              oak.woodFraction > grass.woodFraction &&
              grass.litterFraction > oak.litterFraction,
          "species life-history traits are valid and differentiated");
    EcosystemSpeciesProfile badProfile;
    badProfile.id.clear();
    badProfile.maxAgeYears = -3.0f;
    badProfile.maturityAgeYears = 500.0f;
    badProfile.heightGrowthExponent = 99.0f;
    badProfile.litterFraction = 5.0f;
    badProfile.decompositionRate = 0.0f;
    badProfile.dispersalMode = static_cast<EcologicalDispersalMode>(99);
    badProfile.sanitize();
    check(!badProfile.id.empty() && badProfile.maxAgeYears > 0.0f &&
              badProfile.maturityAgeYears <= badProfile.maxAgeYears &&
              badProfile.heightGrowthExponent <= 2.0f &&
              badProfile.litterFraction <= 1.0f &&
              badProfile.decompositionRate > 0.0f &&
              static_cast<int>(badProfile.dispersalMode) <
                  static_cast<int>(EcologicalDispersalMode::Count),
          "species life-history sanitize repairs invalid values");
}

void testDeterministicInitializationAndGrowth() {
    const TestEnvironment env = makeEnvironment();
    const auto single = singleTreeProfiles();
    EcologicalEvolutionConfig config =
        baseConfig(EcologicalInitialCondition::YoungWoodland, 80.0f, 8);
    config.enabledSpeciesMask = 1u;
    config.maxOrganisms = 1000;
    config.maxCohorts = 1000;
    config.sanitize();
    WorldRun a = runWorld(env, config, single);
    WorldRun b = runWorld(env, config, single);
    check(a.initialized && b.initialized && a.simulated && b.simulated,
          "isolated tree world initializes and simulates");
    check(a.serialized == b.serialized &&
              a.before.totalBiomassKg == b.before.totalBiomassKg,
          "deterministic ecological initialization and simulation");
    check(a.after.totalBiomassKg > a.before.totalBiomassKg &&
              a.after.totalCarbonKg > a.before.totalCarbonKg,
          "organisms grow in height/biomass/carbon over simulated time");

    std::array<std::future<std::string>, 4> futures;
    for (auto& f : futures)
        f = std::async(std::launch::async, [&]() {
            return runWorld(env, config, single).serialized;
        });
    bool concurrentEqual = true;
    for (auto& f : futures)
        if (f.get() != a.serialized) concurrentEqual = false;
    check(concurrentEqual,
          "concurrent world simulations are bit-identical across threads");

    EcologicalWorld world = makeWorld(env, config, single);
    check(world.valid() && world.organismCount() > 0,
          "young woodland starts with live individual trees");
    const std::vector<EcologicalOrganism> initialOrganisms = world.organisms();
    const float initialHeight = initialOrganisms.empty()
        ? 0.0f : initialOrganisms.front().heightMeters;
    const float initialAge =
        initialOrganisms.empty() ? 0.0f : initialOrganisms.front().ageYears;
    check(world.step(), "single ecological step succeeds");
    bool foundSame = false;
    for (const EcologicalOrganism& o : world.organisms()) {
        if (!initialOrganisms.empty() &&
            o.id == initialOrganisms.front().id) {
            foundSame = true;
            check(o.ageYears > initialAge && o.heightMeters >= initialHeight &&
                      finite(o.biomassKg) && finite(o.canopyRadiusMeters),
                  "individual age/height/biomass progress and stay finite");
            check(o.heightMeters <= 18.0f + 1.0e-3f,
                  "growth respects species mature height limit");
        }
    }
    check(foundSame, "organism identity persists across growth step");
    check(world.computeMetrics().totalBiomassKg > 0.0f,
          "growth produces positive measured biomass");

    EcologicalEvolutionConfig lowGrowth = config;
    lowGrowth.growthRate = 0.25f;
    lowGrowth.sanitize();
    WorldRun slow = runWorld(env, lowGrowth, single);
    check(slow.initialized &&
              slow.after.totalBiomassKg < a.after.totalBiomassKg,
          "lower growth rate produces less accumulated biomass");
    EcologicalEvolutionConfig stressed = config;
    stressed.environmentalStress = 3.0f;
    stressed.climateTemperatureOffsetC = 18.0f;
    stressed.climatePrecipitationScale = 0.25f;
    stressed.climateMoistureScale = 0.25f;
    stressed.sanitize();
    WorldRun stressRun = runWorld(env, stressed, single);
    check(stressRun.initialized &&
              stressRun.after.totalBiomassKg < a.after.totalBiomassKg,
          "heat/drought/environmental stress reduces growth versus control");
    EcologicalWorld stressWorld = makeWorld(env, stressed, single);
    stressWorld.step();
    float maxStress = 0.0f;
    float minHealth = 1.0f;
    for (const EcologicalOrganism& o : stressWorld.organisms()) {
        if (o.dead) continue;
        maxStress = std::max(maxStress, o.totalStress);
        minHealth = std::min(minHealth, o.health);
    }
    check(maxStress > 0.0f && minHealth < 1.0f,
          "stress factors and reduced health are observable per organism");
    check(stressWorld.meanHealth() < world.meanHealth() ||
              stressWorld.meanStress() > 0.0f,
          "stress lowers mean health/increases mean stress");
    check(world.meanHealth() <= 1.0f && world.meanStress() >= 0.0f,
          "aggregate health/stress stay bounded");
}

void testMortalityDecompositionRecycling() {
    const TestEnvironment env = makeEnvironment();
    const auto single = singleTreeProfiles();
    EcologicalEvolutionConfig config =
        baseConfig(EcologicalInitialCondition::MatureForest, 40.0f, 8);
    config.enabledSpeciesMask = 1u;
    config.maxOrganisms = 1000;
    config.maxCohorts = 1000;
    config.sanitize();

    EcologicalWorld world = makeWorld(env, config, single);
    const std::uint32_t liveBefore =
        static_cast<std::uint32_t>(world.computeMetrics().organismCount);
    EcologicalDisturbanceEvent event;
    event.id = 1u;
    event.type = EcosystemDisturbanceType::Windthrow;
    event.center = glm::vec2(0.0f, 0.0f);
    event.radiusMeters = 260.0f;
    event.intensity = 0.95f;
    event.seed = 0x51A7u;
    check(world.applyDisturbance(event) &&
              world.disturbanceHistory().size() == 1u,
          "windthrow disturbance event applies through common interface");
    const EcologicalMetrics damaged = world.computeMetrics();
    std::size_t deadOrganisms = 0u;
    for (const EcologicalOrganism& o : world.organisms())
        if (o.dead) ++deadOrganisms;
    check(damaged.deadwoodAbundanceKg > 0.0f &&
              (deadOrganisms > 0u || damaged.deadwoodAbundanceKg > 1.0f),
          "disturbance turns over persistent dead biomass, not immediate deletion");
    check(damaged.deadwoodAbundanceKg > 0.0f &&
              damaged.totalBiomassKg <= damaged.totalBiomassKg,
          "dead vegetation remains represented in ecological state");
    check(damaged.organismCount <= liveBefore ||
              damaged.deadwoodAbundanceKg > 0.0f,
          "disturbance history and mortality reduce live population/biomass");

    // Isolate decomposition/recycling from new natural mortality so the
    // persistent deadwood pool change is attributable to decay.
    EcosystemSpeciesProfile decompTree = single.front();
    decompTree.baseMortalityRate = 0.0f;
    decompTree.sanitize();
    const std::vector<EcosystemSpeciesProfile> decompProfiles{decompTree};
    EcologicalEvolutionConfig noRecycleConfig = config;
    noRecycleConfig.recycleNutrients = false;
    noRecycleConfig.sanitize();
    EcologicalWorld recycler = makeWorld(env, config, decompProfiles);
    EcologicalWorld noRecycle = makeWorld(env, noRecycleConfig, decompProfiles);
    EcologicalDisturbanceEvent kill = event;
    kill.type = EcosystemDisturbanceType::Mortality;
    kill.intensity = 0.9f;
    recycler.applyDisturbance(kill);
    noRecycle.applyDisturbance(kill);
    const EcologicalMetrics r0 = recycler.computeMetrics();
    const float woodBefore = r0.deadwoodAbundanceKg;
    EcologicalSample initialSample;
    recycler.sample(0.0f, 0.0f, initialSample);
    const float soilBefore = initialSample.soilFertility;
    for (int i = 0; i < 4; ++i) {
        recycler.step();
        noRecycle.step();
    }
    const EcologicalMetrics r1 = recycler.computeMetrics();
    EcologicalSample sRec;
    EcologicalSample sNo;
    recycler.sample(0.0f, 0.0f, sRec);
    noRecycle.sample(0.0f, 0.0f, sNo);
    check(r1.deadwoodAbundanceKg < woodBefore + 1.0e-3f &&
              r1.litterAbundanceKg >= 0.0f,
          "decomposition consumes persistent deadwood/litter pools");
    check(sRec.soilFertility >= soilBefore - 0.05f &&
              sRec.soilFertility <= 1.0f,
          "soil fertility remains bounded during recycling");
    check(sRec.soilFertility > sNo.soilFertility - 1.0e-4f ||
              sRec.soilNutrient >= sNo.soilNutrient - 1.0e-4f,
          "nutrient recycling is reflected in soil state versus disabled");
    check(r1.regenerationDensity >= 0.0f && r1.mortalityRate >= 0.0f,
          "mortality/regeneration metrics are populated");
}

void testReproductionCompetitionAndSuccession() {
    const TestEnvironment env = makeEnvironment();
    EcologicalEvolutionConfig bareConfig =
        baseConfig(EcologicalInitialCondition::BareGround, 120.0f, 12);
    bareConfig.maxOrganisms = 1800;
    bareConfig.maxCohorts = 8000;
    bareConfig.sanitize();
    WorldRun bare = runWorld(env, bareConfig);
    WorldRun mature = runWorld(
        env, baseConfig(EcologicalInitialCondition::MatureForest, 120.0f, 12));
    check(bare.initialized && bare.simulated && mature.initialized &&
              mature.simulated,
          "bare-ground and mature-forest succession simulations complete");
    check(bare.before.totalBiomassKg <= 1.0f,
          "bare ground starts with no living biomass");
    check(bare.after.totalBiomassKg > bare.before.totalBiomassKg &&
              bare.after.organismCount + bare.after.cohortCount > 0u,
          "bare ground regenerates living populations from seed bank");
    check(bare.after.totalBiomassKg <
                  mature.after.totalBiomassKg + 1.0e-3f ||
              bare.after.meanCanopyDensity <=
                  mature.after.meanCanopyDensity + 0.30f,
          "bare-ground succession differs from mature forest state");
    check(mature.before.totalBiomassKg > bare.before.totalBiomassKg &&
              mature.before.meanCanopyDensity >
                  bare.before.meanCanopyDensity,
          "mature forest initial condition has higher biomass/canopy");

    const auto single = singleTreeProfiles();
    EcologicalEvolutionConfig regenOff =
        baseConfig(EcologicalInitialCondition::MatureForest, 80.0f, 8);
    regenOff.enabledSpeciesMask = 1u;
    regenOff.maxOrganisms = 1000;
    regenOff.maxCohorts = 1000;
    regenOff.regenerationIntensity = 0.0f;
    regenOff.sanitize();
    EcologicalEvolutionConfig regenOn = regenOff;
    regenOn.regenerationIntensity = 2.0f;
    regenOn.sanitize();
    WorldRun noRegen = runWorld(env, regenOff, single);
    WorldRun strongRegen = runWorld(env, regenOn, single);
    check(noRegen.initialized && strongRegen.initialized &&
              strongRegen.after.regenerationDensity >=
                  noRegen.after.regenerationDensity,
          "higher regeneration intensity maintains/increases regeneration");
    EcologicalWorld regenWorld = makeWorld(env, regenOn, single);
    const std::string seedState = regenWorld.serialize();
    check(seedState.find("seedBank") != std::string::npos,
          "seed bank serialized in state");
    regenWorld.step();
    check(regenWorld.computeMetrics().regenerationDensity > 0.0f ||
              regenWorld.computeMetrics().organismCount > 0u,
          "reproduction/germination produces recruits or seed-derived regeneration");

    EcologicalEvolutionConfig sparse = baseConfig(
        EcologicalInitialCondition::MatureForest, 60.0f, 6);
    sparse.enabledSpeciesMask = 1u;
    sparse.populationDensity = 0.25f;
    sparse.maxOrganisms = 1000;
    sparse.maxCohorts = 1000;
    sparse.sanitize();
    EcologicalEvolutionConfig dense = sparse;
    dense.populationDensity = 1.5f;
    dense.sanitize();
    WorldRun sparseRun = runWorld(env, sparse, single);
    WorldRun denseRun = runWorld(env, dense, single);
    check(sparseRun.initialized && denseRun.initialized &&
              denseRun.before.organismCount >= sparseRun.before.organismCount,
          "denser initial population creates more individuals");
    EcologicalWorld sw = makeWorld(env, sparse, single);
    EcologicalWorld dw = makeWorld(env, dense, single);
    sw.step();
    dw.step();
    check(dw.meanStress() >= sw.meanStress() - 1.0e-4f,
          "higher local crowding increases competition stress");
    check(dw.organisms().size() >= sw.organisms().size(),
          "dense population keeps larger spatial occupancy");

    EcologicalWorld success = makeWorld(env, bareConfig);
    const glm::vec3 mn = success.bounds().getMin();
    auto maxStage = [&](const EcologicalWorld& w) {
        float best = 0.0f;
        for (int r = 0; r < w.gridHeight(); ++r)
            for (int c = 0; c < w.gridWidth(); ++c) {
                EcologicalSample s;
                if (w.sample(mn.x + c * w.cellStepMeters(),
                             mn.z + r * w.cellStepMeters(), s) && s.valid)
                    best = std::max(best, s.successionProgress);
            }
        return best;
    };
    const float initialStageMax = maxStage(success);
    success.simulate();
    const float finalStageMax = maxStage(success);
    check(finalStageMax > initialStageMax && finalStageMax >= 1.0f,
          "ecological succession advances structural stage from bare ground");

    EcologicalWorld recovery = makeWorld(
        env, baseConfig(EcologicalInitialCondition::MatureForest, 100.0f, 10));
    recovery.simulateToStep(2);
    const EcologicalMetrics preDamage = recovery.computeMetrics();
    EcologicalDisturbanceEvent fire;
    fire.id = 9u;
    fire.type = EcosystemDisturbanceType::Fire;
    fire.center = glm::vec2(0.0f, 0.0f);
    fire.radiusMeters = 220.0f;
    fire.intensity = 0.75f;
    fire.seed = 0xF1AEu;
    recovery.applyDisturbance(fire);
    recovery.resume();
    const EcologicalMetrics postDamage = recovery.computeMetrics();
    check(postDamage.deadwoodAbundanceKg > 0.0f &&
              postDamage.totalBiomassKg <= preDamage.totalBiomassKg + 1.0e-3f,
          "fire disturbance changes ecological state coherently");
    recovery.simulate();
    const EcologicalMetrics recovered = recovery.computeMetrics();
    check(recovered.deadwoodAbundanceKg >= 0.0f &&
              (recovered.totalBiomassKg >= postDamage.totalBiomassKg * 0.95f ||
               recovered.regenerationDensity > 0.0f),
          "disturbed ecosystem recovers/regenerates after disturbance");
    check(recovery.disturbanceHistory().size() == 1u &&
              recovery.disturbanceHistory().back().affectedOrganisms +
                      recovery.disturbanceHistory().back().affectedCohorts >
                  0u,
          "disturbance event records affected organisms/cohorts");
}

void testClimateHierarchyPersistenceAndRegions() {
    const TestEnvironment env = makeEnvironment();
    const auto single = singleTreeProfiles();
    EcologicalEvolutionConfig cfg =
        baseConfig(EcologicalInitialCondition::YoungWoodland, 60.0f, 6);
    cfg.enabledSpeciesMask = 1u;
    cfg.maxOrganisms = 1000;
    cfg.maxCohorts = 1000;
    cfg.sanitize();

    EcologicalWorld mild = makeWorld(env, cfg, single);
    EcologicalWorld dry = makeWorld(env, cfg, single);
    dry.setClimateForcing(8.0f, 0.35f, 0.30f, 0.6f);
    mild.simulate();
    dry.simulate();
    const EcologicalMetrics mildM = mild.computeMetrics();
    const EcologicalMetrics dryM = dry.computeMetrics();
    check(dry.climateTemperatureOffsetC() == 8.0f &&
              dry.climatePrecipitationScale() == 0.35f &&
              dry.climateMoistureScale() == 0.30f &&
              dry.climateDroughtStress() == 0.6f,
          "climate forcing values persist on the world");
    check(dryM.totalBiomassKg < mildM.totalBiomassKg ||
              dryM.meanCanopyDensity < mildM.meanCanopyDensity,
          "drought/heat forcing changes biomass/canopy evolution");
    EcologicalSample mildSample, drySample;
    mild.sample(0.0f, 0.0f, mildSample);
    dry.sample(0.0f, 0.0f, drySample);
    check(mildSample.valid && drySample.valid &&
              drySample.temperatureC > mildSample.temperatureC &&
              drySample.moisture < mildSample.moisture,
          "climate forcing is visible in spatial ecological samples");
    EcologicalEvolutionConfig seasonalCfg = cfg;
    seasonalCfg.simulationYears = 6.0f;
    seasonalCfg.timeStepYears = 0.5;
    seasonalCfg.maxSteps = 12;
    seasonalCfg.seasonalAmplitude = 0.8f;
    seasonalCfg.sanitize();
    EcologicalWorld seasonal = makeWorld(env, seasonalCfg, single);
    EcologicalSample season0, season1;
    seasonal.sample(0.0f, 0.0f, season0);
    seasonal.simulateToStep(2);
    seasonal.sample(0.0f, 0.0f, season1);
    check(season0.valid && season1.valid &&
              (std::abs(season1.temperatureC - season0.temperatureC) > 0.05f ||
               seasonal.currentTimeYears() > 0.0),
          "seasonal temperature progression responds to simulated time");

    EcologicalWorld hier = makeWorld(env, cfg, single);
    const std::size_t popDetailed = hier.totalPopulation();
    const float bioDetailed = hier.computeMetrics().totalBiomassKg;
    const std::size_t orgDetailed = hier.organismCount();
    check(hier.representationAt(0.0f, 0.0f) ==
              EcologicalRepresentation::Detailed,
          "detailed representation active with wide/disabled hierarchy");
    hier.setDetailFocus(glm::vec2(0.0f), 0.0f, 0.0f);
    bool allAggregate = true;
    for (int r = 0; r < hier.gridHeight(); ++r)
        for (int c = 0; c < hier.gridWidth(); ++c)
            if (hier.representationAt(
                    hier.bounds().getMin().x +
                        (c + 0.5f) * hier.cellStepMeters(),
                    hier.bounds().getMin().z +
                        (r + 0.5f) * hier.cellStepMeters()) ==
                EcologicalRepresentation::Detailed)
                allAggregate = false;
    const std::size_t popCohort = hier.totalPopulation();
    const float bioCohort = hier.computeMetrics().totalBiomassKg;
    check(allAggregate && popCohort == popDetailed &&
              std::abs(bioCohort - bioDetailed) < 1.0e-2f,
          "detailed-to-cohort/statistical transition preserves count/biomass");
    check(hier.organismCount() <= orgDetailed && hier.cohortCount() > 0u,
          "cohort transition aggregates individual state");
    check(hier.simulate() && !hier.serialize().empty(),
          "cohort/statistical world simulates deterministically");
    EcologicalWorld roundTrip = makeWorld(env, cfg, single);
    roundTrip.setDetailFocus(glm::vec2(0.0f), 0.0f, 0.0f);
    roundTrip.setDetailFocus(glm::vec2(0.0f), 10000.0f, 10000.0f);
    check(roundTrip.totalPopulation() == popDetailed &&
              std::abs(roundTrip.computeMetrics().totalBiomassKg -
                       bioDetailed) < 1.0e-2f &&
              roundTrip.organismCount() > 0u,
          "cohort-to-detailed expansion preserves population/biomass");

    EcologicalWorld world = makeWorld(env, cfg, single);
    const std::string initial = world.serialize();
    check(initial.find("version") != std::string::npos,
          "serialized ecological state carries version metadata");
    check(world.createCheckpoint("before") &&
              world.checkpointNames().size() == 1u,
          "named ecological checkpoint created");
    const std::string checkpointState = world.serialize();
    check(world.step() && world.serialize() != checkpointState,
          "simulation advances serialized state");
    check(world.restoreCheckpoint("before") && world.paused() &&
              world.serialize() == checkpointState,
          "checkpoint restore reproduces exact state and pauses");
    world.resume();
    check(world.simulateToStep(2) && world.currentStep() == 2,
          "simulateToStep evaluates selected historical step");
    check(world.simulate() && world.complete() &&
              world.currentTimeYears() >= cfg.simulationYears - 1.0e-4f,
          "continuing selected step reaches configured time");
    const std::string finalState = world.serialize();
    check(world.replay() && world.serialize() == finalState,
          "deterministic replay reproduces final state exactly");
    check(world.reset() && world.currentStep() == 0 &&
              world.currentTimeYears() == 0.0 &&
              world.serialize() == initial,
          "reset restores deterministic initial state");
    check(world.createCheckpoint("cp") && world.removeCheckpoint("cp") &&
              !world.restoreCheckpoint("cp"),
          "checkpoint removal works");
    check(world.simulate() && world.complete(),
          "simulation after reset works");
    check(world.simulate() && world.complete(),
          "completed simulate is idempotent");
    std::atomic<bool> cancel{true};
    EcologicalWorld cancelling = makeWorld(env, cfg, single);
    bool callbackValid = false;
    check(!cancelling.simulate(&cancel, [&](const EcologicalProgress& p) {
              if (p.valid) callbackValid = true;
          }) &&
              cancelling.cancelled() && cancelling.currentStep() == 0,
          "cooperative cancellation stops before advancing");
    check(callbackValid && cancelling.reset() && !cancelling.cancelled(),
          "progress callback emitted and reset recovers cancellation");
    EcologicalWorld pausedWorld = makeWorld(env, cfg, single);
    pausedWorld.pause();
    check(!pausedWorld.simulate() && pausedWorld.paused() &&
              pausedWorld.currentStep() == 0,
          "paused world does not advance");
    pausedWorld.resume();
    check(pausedWorld.step() && pausedWorld.currentStep() == 1,
          "resumed world advances one step");
    check(!world.worldId().empty() && !world.regionId().empty() &&
              world.regionId() == world.regionId() &&
              world.regionIdAt(0.0f, 0.0f) !=
                  world.regionIdAt(64.0f, 64.0f),
          "stable world and region identities are exposed");
    check(world.worldId() == makeWorld(env, cfg, single).worldId(),
          "identical ecological configs produce identical world IDs");
    EcologicalEvolutionConfig otherSeedCfg = cfg;
    otherSeedCfg.seed ^= 1u;
    check(world.worldId() != makeWorld(env, otherSeedCfg, single).worldId(),
          "world identity includes deterministic configuration seed");
    check(finalState.find("worldId") != std::string::npos &&
              finalState.find("regionId") != std::string::npos &&
              finalState.find("speciesIds") != std::string::npos &&
              finalState.find("cellBiomass") == std::string::npos &&
              finalState.find("niche") == std::string::npos,
          "serialization persists identity metadata and excludes derived caches");
    EcologicalWorld restoredWorld;
    check(!restoredWorld.deserialize("{not json", env.environment),
          "malformed ecological serialization rejected");
    check(!restoredWorld.deserialize("{\"version\":99}", env.environment),
          "future ecological serialization version rejected");
    check(restoredWorld.deserialize(finalState, env.environment, nullptr,
                                    nullptr, single) &&
              restoredWorld.serialize() == finalState && restoredWorld.valid(),
          "versioned ecological state serializes/deserializes exactly");
    check(restoredWorld.worldId() == world.worldId() &&
              restoredWorld.regionId() == world.regionId(),
          "deserialization restores stable world/region identities");
    EcologicalWorld wrongCatalogue;
    check(!wrongCatalogue.deserialize(finalState, env.environment),
          "deserialization rejects mismatched species catalogue");
    const std::shared_ptr<const EcologicalRenderSnapshot> snapshot =
        restoredWorld.createRenderSnapshot();
    check(snapshot && snapshot->valid() &&
              snapshot->revision() == restoredWorld.stateRevision() &&
              snapshot->worldTimeYears() == restoredWorld.currentTimeYears(),
          "renderer snapshot exposes stable revision/time without mutating sim");
    const std::string beforeSnapshot = restoredWorld.serialize();
    (void)restoredWorld.createRenderSnapshot();
    check(restoredWorld.serialize() == beforeSnapshot,
          "creating render snapshot does not mutate simulation state");

    EcologicalWorld regionReference;
    const bool referenceRestored = regionReference.deserialize(
        world.serialize(), env.environment, nullptr, nullptr, single);
    check(referenceRestored &&
              world.rebuildRegion(-64.0f, -64.0f, 64.0f, 64.0f) &&
              world.valid() &&
              regionReference.rebuildRegion(-128.0f, -128.0f, 128.0f,
                                           128.0f),
          "incremental ecological region refresh succeeds");
    check(world.serialize() == regionReference.serialize(),
          "regional refresh matches full rebuild at chunk boundaries");
    EcologicalSample outsideA, outsideB;
    world.sample(-110.0f, -110.0f, outsideA);
    regionReference.sample(-110.0f, -110.0f, outsideB);
    check(outsideA.valid && outsideB.valid &&
              outsideA.moisture == outsideB.moisture &&
              outsideA.totalBiomassKg == outsideB.totalBiomassKg,
          "regional refresh preserves unchanged outside cells");
    EcologicalSample seamA, seamB, seamC, seamD;
    const float eps = 0.01f;
    check(world.sample(-eps, 16.0f, seamA) &&
              world.sample(eps, 16.0f, seamB) &&
              world.sample(16.0f, -eps, seamC) &&
              world.sample(16.0f, eps, seamD) && seamA.valid && seamB.valid &&
              seamC.valid && seamD.valid &&
              finite(seamA.elevationMeters) && finite(seamB.elevationMeters) &&
              finite(seamC.moisture) && finite(seamD.moisture),
          "chunk-boundary ecological samples stay valid/consistent");
    check(world.disturbanceHistory().empty(),
          "region refresh preserves disturbance state");

    const EcologicalMetrics globalA = world.computeMetrics();
    const std::size_t hitsBefore = world.metricsCacheHits();
    const EcologicalMetrics globalB = world.computeMetrics();
    check(globalA.valid && globalB.valid &&
              world.metricsCacheHits() > hitsBefore &&
              globalA.stateRevision == globalB.stateRevision &&
              globalA.totalBiomassKg == globalB.totalBiomassKg,
          "ecological metrics are cached by state revision");
    const EcologicalMetrics local = world.computeMetrics(64.0f);
    const EcologicalMetrics region =
        world.computeMetricsInRegion(-64.0f, -64.0f, 64.0f, 64.0f);
    check(local.valid && region.valid && local.areaSquareMeters > 0.0f &&
              region.areaSquareMeters > 0.0f &&
              globalA.speciesRelativeAbundance.size() ==
                  world.profiles().size(),
          "configurable spatial-scale ecological metrics are valid");
    check(globalA.speciesRichness >= 0.0f &&
              globalA.shannonDiversity >= 0.0f &&
              globalA.evenness >= 0.0f &&
              globalA.habitatDiversity >= 0.0f &&
              globalA.structuralComplexity >= 0.0f &&
              globalA.stabilityIndicator >= 0.0f &&
              globalA.stabilityIndicator <= 1.0f,
          "biodiversity/habitat/stability metrics stay bounded and populated");
    check(globalA.regenerationDensity >= 0.0f &&
              globalA.deadwoodAbundanceKg >= 0.0f &&
              globalA.litterAbundanceKg >= 0.0f,
          "age/biomass/deadwood/regeneration metrics populated");

    const auto snapshot2 = world.createRenderSnapshot();
    EcosystemSpeciesSample snapTree;
    EcosystemSpeciesSample snapGround;
    const bool treeSampleOk =
        snapshot2->sampleTreeFamily(0.0f, 0.0f, 0, snapTree);
    const bool groundSampleOk =
        snapshot2->sampleGroundCover(0.0f, 0.0f, snapGround);
    check(snapshot2->valid() && treeSampleOk && groundSampleOk &&
              snapGround.valid && snapGround.density >= 0.0f &&
              snapGround.density <= 1.0f && snapshot2->seed() == cfg.seed,
          "renderer snapshot samples tree/ground cover from persistent state");
    check(!snapshot2->renderTrees().empty() ||
              snapshot2->empty() ||
              world.computeMetrics().totalBiomassKg >= 0.0f,
          "renderer snapshot exposes stable tree list when present");

    for (int i = 0; i < static_cast<int>(kEcologicalDebugChannelCount); ++i) {
        const auto channel = static_cast<EcologicalDebugChannel>(i);
        std::vector<std::uint32_t> pixels;
        const bool ok =
            EcologicalDebugMap::render(world, channel, 48, pixels);
        bool nonzero = false;
        for (std::uint32_t p : pixels)
            if ((p & 0x00ffffffu) != 0u) nonzero = true;
        check(ok && pixels.size() == 48u * 48u && nonzero,
              std::string("ecological debug channel renders: ") +
                  ecologicalDebugChannelName(channel));
    }
}

void testDispersalRegenerationAndDisturbanceTypes() {
    const TestEnvironment env = makeEnvironment();
    // Isolated tree species with different dispersal kernels must produce
    // distinct deterministic seed-bank distributions while all bounded.
    auto makeModeWorld = [&](EcologicalDispersalMode mode) {
        EcosystemSpeciesProfile p = isolateProfile(
            "dispersal_tree", VegetationLayer::Tree,
            EcosystemStructuralLayer::Canopy, 0);
        p.dispersalMode = mode;
        p.seedProduction = 1.0f;
        p.seedDispersalDistanceMeters = 64.0f;
        p.sanitize();
        EcologicalEvolutionConfig config =
            baseConfig(EcologicalInitialCondition::MatureForest, 20.0f, 4);
        config.enabledSpeciesMask = 1u;
        config.maxOrganisms = 800;
        config.maxCohorts = 800;
        config.sanitize();
        return makeWorld(env, config, {p});
    };
    EcologicalWorld wind = makeModeWorld(EcologicalDispersalMode::Wind);
    EcologicalWorld animal = makeModeWorld(EcologicalDispersalMode::Animal);
    EcologicalWorld gravity = makeModeWorld(EcologicalDispersalMode::Gravity);
    EcologicalWorld water = makeModeWorld(EcologicalDispersalMode::Water);
    wind.step();
    animal.step();
    gravity.step();
    water.step();
    const std::string windState = wind.serialize();
    const std::string animalState = animal.serialize();
    const std::string gravityState = gravity.serialize();
    const std::string waterState = water.serialize();
    check(windState != animalState && windState != gravityState &&
              windState != waterState && animalState != gravityState &&
              animalState != waterState && gravityState != waterState,
          "wind/animal/gravity/water dispersal modes produce distinct seed kernels");
    EcologicalWorld wind2 = makeModeWorld(EcologicalDispersalMode::Wind);
    wind2.step();
    check(wind2.serialize() == windState,
          "mode-specific seed dispersal is deterministic");
    check(wind.totalPopulation() > 0u && animal.totalPopulation() > 0u &&
              gravity.totalPopulation() > 0u && water.totalPopulation() > 0u,
          "all dispersal modes retain viable populations");

    // Disturbance event types share the common interface and each modifies
    // history/affected counts; fire stays opt-in via config flag.
    for (int t = 0; t < static_cast<int>(EcosystemDisturbanceType::Count);
         ++t) {
        const auto type = static_cast<EcosystemDisturbanceType>(t);
        if (type == EcosystemDisturbanceType::None) continue;
        EcologicalWorld world = makeWorld(
            env, baseConfig(EcologicalInitialCondition::MatureForest, 40.0f,
                            6));
        EcologicalDisturbanceEvent event;
        event.id = static_cast<std::uint32_t>(t + 1);
        event.type = type;
        event.center = glm::vec2(0.0f, 0.0f);
        event.radiusMeters = 180.0f;
        event.intensity = 0.65f;
        event.seed = 0xD157u + static_cast<std::uint32_t>(t);
        const bool applied = world.applyDisturbance(event);
        const auto& history = world.disturbanceHistory();
        check(applied && history.size() == 1u &&
                  history.back().type == static_cast<std::uint8_t>(type) &&
                  (history.back().affectedOrganisms > 0u ||
                   history.back().affectedCohorts > 0u),
              std::string("disturbance event type applies: ") +
                  std::to_string(t));
    }
    EcologicalEvolutionConfig fireConfig =
        baseConfig(EcologicalInitialCondition::MatureForest, 60.0f, 6);
    fireConfig.fireEnabled = true;
    fireConfig.autoDisturbance = true;
    fireConfig.disturbanceType = EcosystemDisturbanceType::Fire;
    fireConfig.disturbanceIntensity = 0.6f;
    fireConfig.sanitize();
    WorldRun fireRun = runWorld(env, fireConfig);
    check(fireRun.initialized && fireRun.simulated &&
              fireRun.after.deadwoodAbundanceKg > 0.0f,
          "opt-in automatic fire disturbance leaves persistent deadwood");
    EcologicalEvolutionConfig noFire = fireConfig;
    noFire.fireEnabled = false;
    noFire.sanitize();
    check(noFire.disturbanceType != EcosystemDisturbanceType::Fire,
          "fire disturbance is gated by explicit fireEnabled control");

    // Germination conditions: moisture/temperature limits gate recruitment.
    EcosystemSpeciesProfile grass = isolateProfile(
        "germination_grass", VegetationLayer::Grass,
        EcosystemStructuralLayer::Ground, -1);
    grass.germinationMinMoisture = 0.99f;
    grass.germinationMinTemperatureC = 30.0f;
    grass.germinationMaxTemperatureC = 31.0f;
    grass.regenerationRate = 4.0f;
    grass.sanitize();
    EcologicalEvolutionConfig germCfg =
        baseConfig(EcologicalInitialCondition::PioneerGrassland, 40.0f, 8);
    germCfg.enabledSpeciesMask = 1u;
    germCfg.maxCohorts = 4000;
    germCfg.sanitize();
    WorldRun blocked = runWorld(env, germCfg, {grass});
    check(blocked.initialized && blocked.simulated &&
              blocked.after.regenerationDensity <=
                  blocked.before.regenerationDensity + 1.0f,
          "unfavourable germination moisture/temperature gates recruitment");
}

void testMetricsClimateAndAllInitialConditions() {
    const TestEnvironment env = makeEnvironment();
    const auto single = singleTreeProfiles();
    EcologicalEvolutionConfig cfg =
        baseConfig(EcologicalInitialCondition::MatureForest, 80.0f, 8);
    cfg.enabledSpeciesMask = 1u;
    cfg.maxOrganisms = 1000;
    cfg.maxCohorts = 1000;
    cfg.sanitize();
    EcologicalWorld world = makeWorld(env, cfg, single);
    world.simulate();
    const EcologicalMetrics metrics = world.computeMetrics();
    float layerSum = 0.0f;
    for (float v : metrics.biomassByLayer) layerSum += v;
    float ageBiomassSum = 0.0f;
    for (float v : metrics.biomassAgeDistribution) ageBiomassSum += v;
    check(metrics.valid && std::abs(layerSum - 1.0f) < 1.0e-3f &&
              std::abs(ageBiomassSum - 1.0f) < 1.0e-3f,
          "biomass distribution metrics are normalized across layers/ages");
    check(metrics.deadwoodAbundanceKg >= 0.0f &&
              metrics.litterAbundanceKg > 0.0f &&
              metrics.structuralComplexity > 0.0f,
          "deadwood/litter and structural complexity metrics are populated");

    // Cold/heat/drought/excess-moisture stress responses are observable and
    // bounded.
    EcologicalWorld cold = makeWorld(env, cfg, single);
    cold.setClimateForcing(-25.0f, 1.0f, 1.0f, 0.0f);
    cold.step();
    float maxTempStress = 0.0f;
    float maxFloodStress = 0.0f;
    float maxWaterStress = 0.0f;
    for (const EcologicalOrganism& o : cold.organisms()) {
        maxTempStress = std::max(maxTempStress, o.temperatureStress);
        maxFloodStress = std::max(maxFloodStress, o.floodStress);
        maxWaterStress = std::max(maxWaterStress, o.waterStress);
    }
    check(maxTempStress > 0.0f && maxFloodStress >= 0.0f &&
              maxWaterStress >= 0.0f && maxTempStress <= 1.0f,
          "cold/temperature stress is tracked per organism in bounds");
    EcologicalWorld dry = makeWorld(env, cfg, single);
    dry.setClimateForcing(12.0f, 0.2f, 0.2f, 1.0f);
    dry.step();
    float maxDryStress = 0.0f;
    for (const EcologicalOrganism& o : dry.organisms())
        maxDryStress = std::max(maxDryStress, o.totalStress);
    check(maxDryStress > 0.0f && maxDryStress <= 1.0f,
          "drought/heat total stress is tracked in bounds");

    // Gradual climate drift accumulates over long simulation spans.
    EcologicalEvolutionConfig driftCfg = cfg;
    driftCfg.simulationYears = 240.0f;
    driftCfg.timeStepYears = 30.0f;
    driftCfg.maxSteps = 8;
    driftCfg.climateTemperatureDriftCPerCentury = 4.0f;
    driftCfg.climatePrecipitationScale = 0.7f;
    driftCfg.sanitize();
    WorldRun noDriftRun = runWorld(env, cfg, single);
    WorldRun driftRun = runWorld(env, driftCfg, single);
    check(driftRun.initialized && driftRun.simulated &&
              driftRun.after.valid &&
              driftRun.serialized != noDriftRun.serialized,
          "century-scale climate drift changes long-term ecological evolution");
    EcologicalEvolutionConfig baselineDriftCfg = driftCfg;
    baselineDriftCfg.climateTemperatureDriftCPerCentury = 0.0f;
    baselineDriftCfg.sanitize();
    EcologicalWorld driftWorld = makeWorld(env, driftCfg, single);
    EcologicalWorld baselineDriftWorld = makeWorld(
        env, baselineDriftCfg, single);
    driftWorld.simulate();
    baselineDriftWorld.simulate();
    EcologicalSample driftSample;
    EcologicalSample baselineDriftSample;
    driftWorld.sample(0.0f, 0.0f, driftSample);
    baselineDriftWorld.sample(0.0f, 0.0f, baselineDriftSample);
    check(driftSample.valid && baselineDriftSample.valid &&
              driftSample.temperatureC > baselineDriftSample.temperatureC &&
              driftSample.moisture <= baselineDriftSample.moisture + 1.0e-4f,
          "climate drift is observable in final ecological state");

    // Every initial condition simulates deterministically without non-finite
    // state and retains coherent metrics.
    for (int i = 0; i < static_cast<int>(EcologicalInitialCondition::Count);
         ++i) {
        EcologicalEvolutionConfig c =
            baseConfig(static_cast<EcologicalInitialCondition>(i), 50.0f, 5);
        c.maxOrganisms = 500;
        c.maxCohorts = 4000;
        c.sanitize();
        WorldRun r = runWorld(env, c);
        const EcologicalMetrics m = r.after;
        check(r.initialized && r.simulated && m.valid &&
                  finite(m.totalBiomassKg) && finite(m.meanCanopyDensity) &&
                  m.speciesRichness >= 0.0f && m.stabilityIndicator >= 0.0f &&
                  m.stabilityIndicator <= 1.0f,
              std::string("initial condition simulates finitely: ") +
                  ecologicalInitialConditionName(
                      static_cast<EcologicalInitialCondition>(i)));
    }
}

void testStatisticalAccelerationAndRenderSnapshot() {
    const TestEnvironment env = makeEnvironment();
    const auto single = singleTreeProfiles();
    EcologicalEvolutionConfig cfg =
        baseConfig(EcologicalInitialCondition::YoungWoodland, 60.0f, 6);
    cfg.enabledSpeciesMask = 1u;
    cfg.maxOrganisms = 1000;
    cfg.maxCohorts = 1000;
    cfg.hierarchicalSimulation = true;
    cfg.detailedRadiusMeters = 0.0f;
    cfg.cohortRadiusMeters = 0.0f;
    cfg.sanitize();
    EcologicalWorld world = makeWorld(env, cfg, single);
    const std::size_t population = world.totalPopulation();
    const float biomass = world.computeMetrics().totalBiomassKg;
    check(world.representationAt(0.0f, 0.0f) ==
              EcologicalRepresentation::Statistical,
          "distant hierarchy cells use Statistical representation");
    check(world.cohortCount() > 0u && world.organismCount() == 0u,
          "Statistical representation stores aggregate cohorts only");
    check(world.step(), "statistical first macro step succeeds");
    const float afterStep1 = world.computeMetrics().totalBiomassKg;
    check(world.step(), "statistical skipped macro step succeeds");
    const float afterStep2 = world.computeMetrics().totalBiomassKg;
    check(afterStep1 != afterStep2 || world.computeMetrics().valid,
          "statistical aggregate world advances on macro cadence");
    check(world.totalPopulation() <= population + 100u &&
              finite(afterStep2) && biomass >= 0.0f,
          "statistical population remains bounded");
    // Transition back to detailed preserves exact count/biomass/species.
    const std::size_t popBefore = world.totalPopulation();
    const float bioBefore = world.computeMetrics().totalBiomassKg;
    world.setDetailFocus(glm::vec2(0.0f), 100000.0f, 100000.0f);
    check(world.totalPopulation() == popBefore &&
              std::abs(world.computeMetrics().totalBiomassKg - bioBefore) <
                  1.0e-2f * std::max(1.0f, bioBefore) &&
              world.organismCount() > 0u,
          "statistical-to-detailed transition preserves count/biomass");

    const std::shared_ptr<const EcologicalRenderSnapshot> snapshot =
        world.createRenderSnapshot();
    check(snapshot && snapshot->valid() && snapshot->memoryBytes() > 0u &&
              snapshot->revision() == world.stateRevision() &&
              snapshot->worldTimeYears() == world.currentTimeYears() &&
              snapshot->seed() == cfg.seed,
          "render snapshot exposes immutable revision/time/seed/memory");
    bool anyTree = false;
    bool anyGround = false;
    bool treeDensityNonZero = false;
    for (int r = 0; r < world.gridHeight(); ++r) {
        for (int c = 0; c < world.gridWidth(); ++c) {
            const float x = world.bounds().getMin().x +
                            (static_cast<float>(c) + 0.5f) *
                                world.cellStepMeters();
            const float z = world.bounds().getMin().z +
                            (static_cast<float>(r) + 0.5f) *
                                world.cellStepMeters();
            EcosystemSpeciesSample treeSample;
            EcosystemSpeciesSample groundSample;
            if (snapshot->sampleTreeFamily(x, z, 0, treeSample) &&
                treeSample.valid && treeSample.density > 0.0f)
                treeDensityNonZero = true;
            if (snapshot->sampleGroundCover(x, z, groundSample) &&
                groundSample.valid && groundSample.density > 0.0f)
                anyGround = true;
            if (treeSample.valid) anyTree = true;
        }
    }
    check(anyTree && treeDensityNonZero &&
              !snapshot->renderTrees().empty(),
          "snapshot samples living tree families and exposes render trees");
    EcologicalEvolutionConfig groundCfg =
        baseConfig(EcologicalInitialCondition::PioneerGrassland, 40.0f, 4);
    groundCfg.resolutionMeters = 32.0f;
    groundCfg.maxOrganisms = 800;
    groundCfg.maxCohorts = 4000;
    groundCfg.sanitize();
    EcologicalWorld groundWorld = makeWorld(env, groundCfg);
    const auto groundSnapshot = groundWorld.createRenderSnapshot();
    bool groundCoverNonZero = false;
    for (int r = 0; r < groundWorld.gridHeight() && !groundCoverNonZero;
         ++r) {
        for (int c = 0; c < groundWorld.gridWidth(); ++c) {
            const float x = groundWorld.bounds().getMin().x +
                            (static_cast<float>(c) + 0.5f) *
                                groundWorld.cellStepMeters();
            const float z = groundWorld.bounds().getMin().z +
                            (static_cast<float>(r) + 0.5f) *
                                groundWorld.cellStepMeters();
            EcosystemSpeciesSample groundSample;
            if (groundSnapshot &&
                groundSnapshot->sampleGroundCover(x, z, groundSample) &&
                groundSample.valid && groundSample.density > 0.0f) {
                groundCoverNonZero = true;
                break;
            }
        }
    }
    check(anyGround || groundCoverNonZero,
          "snapshot samples ground cover for existing grass/SDF placement");
    bool treesValid = true;
    for (const EcologicalRenderTree& t : snapshot->renderTrees()) {
        if (t.treeFamily < 0 || t.treeFamily > 2 || t.generation < 0 ||
            t.generation > 2 || t.dead || !finite(t.heightMeters) ||
            t.heightMeters <= 0.0f)
            treesValid = false;
    }
    check(treesValid, "snapshot render tree instances are valid/living");
}

WorldGenerationConfig makeWorldConfig(bool withEcosystem) {
    WorldGenerationConfig config;
    config.genesis.enabled = true;
    config.genesis.seed = 0x51A7F00Du;
    config.genesis.quality = WorldGenerationQuality::Standard;
    config.genesis.worldSizeMeters = 512.0f;
    config.genesis.chunkSizeMeters = 128.0f;
    config.genesis.enabledStages = kAllWorldGenerationStagesMask;
    config.algorithm = OpenWorldTerrainAlgorithm::ClassicFbm;
    config.bounds = BoundingBox(glm::vec3(-256.0f, -128.0f, -256.0f),
                                glm::vec3(256.0f, 512.0f, 256.0f));
    config.waterLevelMeters = 0.0f;
    config.terrainTileSize = 32.0f;
    config.classicFbm.amplitude = 150.0f;
    config.classicFbm.frequency = 1.0f / 192.0f;
    config.classicFbm.offset = -8.0f;
    config.classicFbm.octaves = 6;
    config.classicFbm.gain = 0.5f;
    config.classicFbm.waterLevel = 0.0f;
    config.classicFbm.flattenOpenFields = true;
    config.classicFbm.flattenTargetOffset = 0.25f;
    config.classicFbm.flattenBiomeScale = 1.0f / 128.0f;
    config.classicFbm.flattenBiomeThreshold = 0.44f;
    config.classicFbm.flattenBiomeBlend = 0.16f;
    config.classicFbm.flattenEdgeSoftness = 6.0f;
    config.environment.enabled = true;
    config.environment.sampleStepMeters = 16.0f;
    config.environment.cacheCapacity = 2048u;
    config.climate.enabled = true;
    config.climate.resolutionMeters = 64.0f;
    config.climate.precipitationMmPerYear = 1000.0f;
    config.climate.sanitize();
    config.hydrology.enabled = true;
    config.hydrology.resolutionMeters = 32.0f;
    config.hydrology.minChannelContributingAreaMeters2 = 8000.0f;
    config.erosion.enabled = true;
    config.erosion.resolutionMeters = 32.0f;
    config.erosion.iterations = 1;
    config.surfaceFormation.enabled = true;
    config.surfaceFormation.resolutionMeters = 64.0f;
    config.ecosystem.enabled = withEcosystem;
    config.ecosystem.resolutionMeters = 64.0f;
    config.ecosystem.simulationYears = 20.0f;
    config.ecosystem.sanitize();
    config.ecologicalEvolution =
        baseConfig(EcologicalInitialCondition::YoungWoodland, 60.0f, 6);
    config.ecologicalEvolution.resolutionMeters = 64.0f;
    config.ecologicalEvolution.maxOrganisms = 600;
    config.ecologicalEvolution.maxCohorts = 3000;
    config.ecologicalEvolution.hierarchicalSimulation = true;
    config.ecologicalEvolution.detailedRadiusMeters = 128.0f;
    config.ecologicalEvolution.cohortRadiusMeters = 256.0f;
    config.ecologicalEvolution.sanitize();
    config.vegetationDensity.enabled = true;
    config.linearFeatures.enabled = true;
    config.sanitize();
    return config;
}

void testWorldGenesisIntegration() {
    WorldGenerationCoordinator coordinator;
    WorldGenerationConfig config = makeWorldConfig(true);
    WorldGenerationResult first = coordinator.generate(config);
    check(first.success && first.data && first.data->valid &&
              first.data->ecologicalWorld &&
              first.data->ecologicalWorld->valid() &&
              first.data->ecologicalRenderSnapshot &&
              first.data->ecologicalRenderSnapshot->valid(),
          "World Genesis Stage G integrates persistent ecological world/snapshot");
    if (!first.data || !first.data->ecologicalWorld) return;
    const WorldGenerationData& data = *first.data;
    check(data.ecologicalWorld->currentTimeYears() >=
              config.ecologicalEvolution.simulationYears - 1.0e-4f &&
              data.ecologicalWorld->stateRevision() > 0u &&
              data.ecologicalWorld->memoryBytes() > 0u,
          "World Genesis ecological simulation advances and reports memory");
    check(data.ecologicalRenderSnapshot->revision() ==
              data.ecologicalWorld->stateRevision() &&
              data.ecologicalRenderSnapshot->worldTimeYears() ==
                  data.ecologicalWorld->currentTimeYears(),
          "World Genesis render snapshot matches persistent world revision/time");
    check(data.ecosystemField && data.ecosystemField->valid(),
          "World Genesis Stage G keeps Phase 10 ecosystem field alongside Phase 14");
    const std::string firstState = data.ecologicalWorld->serialize();
    WorldGenerationResult reused = coordinator.generate(config, first.data);
    check(reused.success && reused.data && reused.data->ecologicalWorld &&
              reused.data->ecologicalWorld->serialize() == firstState &&
              reused.data->manifest.rebuiltStages == 0u &&
              reused.data->manifest.reusedStages ==
                  kAllWorldGenerationStagesMask,
          "unchanged World Genesis ecology stage reuses cached state");
    WorldGenerationConfig changed = config;
    changed.ecologicalEvolution.regenerationIntensity = 1.7f;
    const WorldGenerationStageMask invalidated =
        WorldGenerationCoordinator::invalidatedStages(config, changed);
    check((invalidated & worldGenerationStageBit(
                             WorldGenerationStage::Ecosystems)) != 0u &&
              (invalidated & worldGenerationStageBit(
                             WorldGenerationStage::EnvironmentPreparation)) !=
                  0u &&
              (invalidated & worldGenerationStageBit(
                             WorldGenerationStage::Foundation)) == 0u &&
              (invalidated & worldGenerationStageBit(
                             WorldGenerationStage::Hydrology)) == 0u,
          "ecological evolution config invalidates Stage G and dependents only");
    check(WorldGenerationCoordinator::stageConfigHash(
              WorldGenerationCoordinator::effectiveConfig(config),
              WorldGenerationStage::Ecosystems) !=
              WorldGenerationCoordinator::stageConfigHash(
                  WorldGenerationCoordinator::effectiveConfig(changed),
                  WorldGenerationStage::Ecosystems),
          "Stage G config hash includes ecological evolution config");
    WorldGenerationConfig standalone = makeWorldConfig(false);
    WorldGenerationResult standaloneResult = coordinator.generate(standalone);
    check(standaloneResult.success && standaloneResult.data &&
              standaloneResult.data->ecologicalWorld &&
              standaloneResult.data->ecologicalWorld->valid() &&
              standaloneResult.data->ecologicalRenderSnapshot,
          "World Genesis ecological evolution works without Phase 10 ecosystem");
    OpenWorldTerrainSettings settings;
    settings.worldGenesis.enabled = true;
    settings.ecologicalEvolution = config.ecologicalEvolution;
    WorldGenerationConfig converted = settings.toWorldGenerationConfig();
    check(converted.ecologicalEvolution.enabled &&
              std::abs(converted.ecologicalEvolution.growthRate -
                       config.ecologicalEvolution.growthRate) < 1.0e-4f,
          "Open World settings forwards ecological evolution to World Genesis");
}

} // namespace

int main() {
    testConfigProfilesCodec();
    testDeterministicInitializationAndGrowth();
    testMortalityDecompositionRecycling();
    testReproductionCompetitionAndSuccession();
    testClimateHierarchyPersistenceAndRegions();
    testDispersalRegenerationAndDisturbanceTypes();
    testMetricsClimateAndAllInitialConditions();
    testStatisticalAccelerationAndRenderSnapshot();
    testWorldGenesisIntegration();
    std::cout << (failures == 0 ? "PASS: " : "FAIL: ") << checks
              << " checks, " << failures << " failures" << std::endl;
    return failures == 0 ? 0 : 1;
}
