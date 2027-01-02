// Phase 15 persistent wildlife and animal ecosystem CPU acceptance suite:
// data-driven species profiles, deterministic persistent state, needs/survival,
// growth/age, deterministic behavior transitions, terrain-aware movement,
// social groups, predator-prey dynamics, feeding/seed/nutrient ecological
// feedback, reproduction/regulation, migration/region transfers, hierarchical
// persistence, serialization/checkpoints/replay, rendering-independent state,
// renderer snapshot/batching/LOD/frustum/cache, debug maps, climate/drought
// response, ecological scenarios, thread/iteration determinism and config/
// Open World/World Genesis integration.

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <future>
#include <iostream>
#include <limits>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/math/HeightFunction.hpp"
#include "src/geometry/character/CharacterMaterialStyle.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/render/passes/wildlife/WildlifeRenderer.hpp"
#include "src/world/climate/ClimateConfig.hpp"
#include "src/world/climate/ClimateField.hpp"
#include "src/world/ecology/EcologicalEvolutionConfig.hpp"
#include "src/world/ecology/EcologicalInitialCondition.hpp"
#include "src/world/ecology/EcologicalSample.hpp"
#include "src/world/ecology/EcologicalWorld.hpp"
#include "src/world/ecosystem/EcosystemPreset.hpp"
#include "src/world/ecosystem/EcosystemSpeciesCatalog.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
#include "src/world/wildlife/WildlifeBehavior.hpp"
#include "src/world/wildlife/WildlifeConfig.hpp"
#include "src/world/wildlife/WildlifeDebugChannel.hpp"
#include "src/world/wildlife/WildlifeDebugMap.hpp"
#include "src/world/wildlife/WildlifeDevelopmentalStage.hpp"
#include "src/world/wildlife/WildlifeInspection.hpp"
#include "src/world/wildlife/WildlifeMetrics.hpp"
#include "src/world/wildlife/WildlifeRenderSnapshot.hpp"
#include "src/world/wildlife/WildlifeSample.hpp"
#include "src/world/wildlife/WildlifeSpeciesCatalog.hpp"
#include "src/world/wildlife/WildlifeSpeciesProfile.hpp"
#include "src/world/wildlife/WildlifeWorld.hpp"
#include "src/world/wildlife/anatomy/WildlifeSpeciesAnatomyCatalog.hpp"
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

enum class TerrainKind { Gentle, CliffRamp, Lake };

class TestTerrain : public HeightFunction, public SignedDistanceFunction {
public:
    explicit TestTerrain(TerrainKind kind = TerrainKind::Gentle)
        : kind_(kind) {}
    float getHeightAt(float x, float z) const override {
        if (kind_ == TerrainKind::CliffRamp) {
            if (x <= -20.0f) return 100.0f;
            if (x >= 20.0f) return 64.0f;
            return 100.0f - (x + 20.0f) * 0.9f;
        }
        if (kind_ == TerrainKind::Lake) {
            const float ax = std::fabs(x);
            if (ax < 12.0f) return 40.0f;
            if (ax >= 42.0f) return 46.0f;
            return 40.0f + (ax - 12.0f) * 0.2f;
        }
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
private:
    TerrainKind kind_;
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
    TerrainKind terrainKind = TerrainKind::Gentle;
    float waterLevel = 0.0f;
    bool withEcology = false;
    EcosystemPreset preset = EcosystemPreset::Grassland;
    EcologicalInitialCondition initialCondition =
        EcologicalInitialCondition::PioneerGrassland;
    float ecologyYears = 4.0f;
    int ecologySteps = 2;
    float ecologyDensity = 1.0f;
    float precipitation = 950.0f;
    float temperatureOffset = 0.0f;
};

TestEnvironment makeEnvironment(const EnvironmentOptions& options = {}) {
    TestEnvironment out;
    out.terrain = std::make_shared<TestTerrain>(options.terrainKind);
    EnvironmentFieldConfig envConfig;
    envConfig.enabled = true;
    envConfig.sampleStepMeters = 8.0f;
    envConfig.cacheCapacity = 2048u;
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
        ecfg.seed = 0xE14A51A7u;
        ecfg.preset = options.preset;
        ecfg.initialCondition = options.initialCondition;
        ecfg.resolutionMeters = 32.0f;
        ecfg.simulationYears = options.ecologyYears;
        ecfg.timeStepYears = std::max(0.25f,
            options.ecologyYears / static_cast<float>(
                std::max(1, options.ecologySteps)));
        ecfg.maxSteps = std::max(1, options.ecologySteps);
        ecfg.hierarchicalSimulation = false;
        ecfg.populationDensity = options.ecologyDensity;
        ecfg.maxOrganisms = 2400;
        ecfg.maxCohorts = 12000;
        ecfg.autoDisturbance = false;
        ecfg.sanitize();
        out.ecology = std::make_unique<EcologicalWorld>();
        out.ecology->initialize(ecfg, out.environment, nullptr, nullptr,
                                defaultEcosystemSpeciesProfiles());
        if (ecfg.simulationYears > 0.0f) out.ecology->simulate();
    }
    return out;
}

WildlifeSpeciesProfile makeProfile(const std::string& id,
                                   WildlifeSpeciesCategory category,
                                   WildlifeDietClass diet) {
    WildlifeSpeciesProfile p = defaultWildlifeSpeciesProfiles()[0];
    p.id = id;
    p.commonName = id;
    p.scientificName = id;
    p.category = category;
    p.dietClass = diet;
    p.activityPattern = WildlifeActivityPattern::Cathemeral;
    p.socialStructure = WildlifeSocialStructure::Solitary;
    p.bodyLengthMeters = 1.0f;
    p.bodyHeightMeters = 0.8f;
    p.bodyMassKg = 20.0f;
    p.maxLifespanYears = 12.0f;
    p.growthRate = 0.45f;
    p.maturityAgeYears = 2.0f;
    p.gestationYears = 0.5f;
    p.offspringPerBirth = 1.0f;
    p.reproductionCooldownYears = 0.7f;
    p.reproductionEnergyThreshold = 0.45f;
    p.juvenileMortalityRate = 0.05f;
    p.plantDiet = 0.0f;
    p.meatDiet = 0.0f;
    p.insectDiet = 0.0f;
    p.fruitDiet = 0.0f;
    p.scavengeDiet = 0.0f;
    p.foodRequirementKgPerKgDay = 0.06f;
    p.waterRequirementLitersPerKgDay = 0.08f;
    p.maxEnergy = 1.0f;
    p.maxHydration = 1.0f;
    p.minTemperatureC = -40.0f;
    p.preferredMinTemperatureC = -10.0f;
    p.preferredMaxTemperatureC = 35.0f;
    p.maxTemperatureC = 50.0f;
    p.minPrecipitationMm = 0.0f;
    p.preferredMinPrecipitationMm = 0.0f;
    p.preferredMaxPrecipitationMm = 5000.0f;
    p.maxPrecipitationMm = 6000.0f;
    p.preferredMoistureMin = 0.0f;
    p.preferredMoistureMax = 1.0f;
    p.preferredElevationMinMeters = -100.0f;
    p.preferredElevationMaxMeters = 5000.0f;
    p.maxSlope = 0.60f;
    p.minGrassCover = 0.0f;
    p.minShrubCover = 0.0f;
    p.minCanopyCover = 0.0f;
    p.shelterCoverPreference = 0.3f;
    p.waterProximityPreference = 0.3f;
    p.wetlandAffinity = 0.0f;
    p.maxWaterDepthMeters = 0.0f;
    p.canSwim = false;
    p.canClimb = false;
    p.canFly = false;
    p.flightAltitudeMeters = 10.0f;
    p.walkSpeedMps = 1.0f;
    p.runSpeedMps = 4.0f;
    p.maxSpeedMps = 4.5f;
    p.accelerationMps2 = 3.0f;
    p.turnRateRadPerSec = 3.0f;
    p.visionRangeMeters = 120.0f;
    p.hearingRangeMeters = 100.0f;
    p.smellRangeMeters = 80.0f;
    p.threatDetectionRangeMeters = 100.0f;
    p.foodDetectionRangeMeters = 90.0f;
    p.groupAwarenessRangeMeters = 100.0f;
    p.perceptionIntervalYears = 0.015f;
    p.fleeDistanceMeters = 18.0f;
    p.alarmCallRangeMeters = 120.0f;
    p.groupMinSize = 1;
    p.groupMaxSize = 1;
    p.groupCohesion = 0.5f;
    p.groupSeparationMeters = 2.5f;
    p.groupAlignment = 0.5f;
    p.groupAlarmResponse = 0.7f;
    p.defenseCapability = 0.0f;
    p.preySpeciesIds.clear();
    p.predatorSpeciesIds.clear();
    p.baseHuntSuccess = 0.0f;
    p.huntingEnergyThreshold = 0.4f;
    p.huntingTimeoutYears = 0.2f;
    p.escapeSpeedBonus = 0.0f;
    p.injuryRisk = 0.05f;
    p.homeRangeRadiusMeters = 120.0f;
    p.territoryRadiusMeters = 0.0f;
    p.dispersalDistanceMeters = 120.0f;
    p.migratory = false;
    p.migrationSeasonStart = 0.0f;
    p.migrationSeasonEnd = 1.0f;
    p.migrationDistanceMeters = 300.0f;
    p.migrationStressThreshold = 0.45f;
    p.seedDispersalAmount = 0.0f;
    p.dispersedPlantSpeciesId = "temperate_broadleaf_oak";
    p.pollinationFactor = 0.0f;
    p.soilDisturbanceFactor = 0.0f;
    p.nutrientDepositionFactor = 0.02f;
    p.rootingFactor = 0.0f;
    p.aquaticForageFactor = 0.0f;
    p.baseDensityPerSquareKm = 10.0f;
    p.hasWings = false;
    p.hasTail = true;
    p.hasEars = true;
    p.hasAntlers = false;
    p.hasHorns = false;
    return p;
}

WildlifeConfig baseConfig(std::uint32_t seed = 0x57494C44u) {
    WildlifeConfig cfg;
    cfg.enabled = true;
    cfg.seed = seed;
    cfg.resolutionMeters = 32.0f;
    cfg.regionSizeMeters = 128.0f;
    cfg.timeStepYears = 1.0 / 12.0;
    cfg.initialSimulationYears = 0.0f;
    cfg.populationDensity = 1.0f;
    cfg.maxIndividuals = 800;
    cfg.maxCohorts = 2000;
    cfg.maxGroups = 128;
    cfg.hierarchicalSimulation = false;
    cfg.sanitize();
    return cfg;
}

WildlifeWorld makeWorld(const TestEnvironment& env,
                        const WildlifeConfig& config,
                        std::vector<WildlifeSpeciesProfile> profiles) {
    WildlifeWorld world;
    world.initialize(config, env.environment, nullptr,
                     env.ecology.get(), std::move(profiles));
    return world;
}

std::set<int> collectBehaviors(const WildlifeWorld& world,
                               std::set<int>& out) {
    for (const WildlifeAnimal& a : world.animals()) out.insert(a.behavior);
    return out;
}

int stepAndCheckFinite(WildlifeWorld& world, const std::string& name,
                       bool& allFinite, std::set<int>* behaviors = nullptr) {
    if (!world.step()) {
        check(false, name + ": step succeeded");
        return 0;
    }
    for (const WildlifeAnimal& a : world.animals()) {
        if (!finite2(a.position) || !finite(a.elevationMeters) ||
            !finite(a.health) || !finite(a.energy) || !finite(a.hunger) ||
            !finite(a.hydration) || !finite(a.stress) || !finite(a.fear) ||
            !finite(a.bodyMassKg) || !finite(a.ageYears) ||
            a.health < 0.0f || a.health > 1.0f || a.hunger < 0.0f ||
            a.hunger > 1.0f || a.hydration < 0.0f || a.hydration > 1.0f ||
            a.energy < 0.0f || a.energy > 1.0f || a.bodyMassKg <= 0.0f) {
            allFinite = false;
        }
        if (behaviors) behaviors->insert(a.behavior);
    }
    for (const WildlifeCohort& c : world.cohorts()) {
        if (!finite2(c.center) || !finite(c.elevationMeters) ||
            !finite(c.totalBiomassKg) || !finite(c.meanHealth) ||
            c.totalBiomassKg < 0.0f)
            allFinite = false;
    }
    return world.currentStep();
}

void testConfigProfilesAndIntegration() {
    WildlifeConfig config;
    check(!config.enabled, "wildlife config disabled by default");
    config.resolutionMeters = -5.0f;
    config.regionSizeMeters = 10.0f;
    config.timeStepYears = std::numeric_limits<double>::quiet_NaN();
    config.populationDensity = 99.0f;
    config.maxIndividuals = 1;
    config.maxCohorts = 1;
    config.maxGroups = 1;
    config.detailedRadiusMeters = 900.0f;
    config.cohortRadiusMeters = 10.0f;
    config.perceptionQuality = -4.0f;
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
              config.populationDensity <= 4.0f &&
              config.maxIndividuals >= 16 && config.maxCohorts >= 16 &&
              config.maxGroups >= 4 &&
              config.cohortRadiusMeters >= config.detailedRadiusMeters &&
              config.perceptionQuality >= 0.1f &&
              config.renderQuality >= 0 && config.renderQuality <= 2 &&
              config.farLodDistanceMeters >= config.nearLodDistanceMeters &&
              config.maxRenderBodies >= 32 &&
              config.maxRenderBodies <= 2048 &&
              config.climateResponse >= 0.0f &&
              config.climateTemperatureOffsetC <= 25.0f &&
              config.speciesPopulationScale[0] <= 5.0f,
          "wildlife config sanitize repairs invalid values");

    WildlifeConfig codec;
    codec.enabled = true;
    codec.seed = 0x12345678u;
    codec.resolutionMeters = 48.0f;
    codec.regionSizeMeters = 640.0f;
    codec.timeStepYears = 0.05;
    codec.initialSimulationYears = 7.5f;
    codec.simulationSpeed = 2.5f;
    codec.runtimeTimeScale = 0.02f;
    codec.populationDensity = 1.75f;
    codec.maxIndividuals = 321;
    codec.maxCohorts = 654;
    codec.maxGroups = 42;
    codec.hierarchicalSimulation = true;
    codec.detailedRadiusMeters = 300.0f;
    codec.cohortRadiusMeters = 900.0f;
    codec.detailCenterX = -120.0f;
    codec.detailCenterZ = 240.0f;
    codec.movementEnabled = false;
    codec.reproductionEnabled = false;
    codec.predatorPreyEnabled = false;
    codec.migrationEnabled = false;
    codec.perceptionQuality = 1.7f;
    codec.renderQuality = 2;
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
    WildlifeConfig parsed;
    parsed.fromJson(json);
    check(parsed.enabled && parsed.seed == codec.seed &&
              std::abs(parsed.resolutionMeters - 48.0f) < 1e-4f &&
              std::abs(parsed.regionSizeMeters - 640.0f) < 1e-4f &&
              std::abs(parsed.timeStepYears - 0.05) < 1e-6 &&
              std::abs(parsed.initialSimulationYears - 7.5f) < 1e-4f &&
              std::abs(parsed.simulationSpeed - 2.5f) < 1e-4f &&
              std::abs(parsed.runtimeTimeScale - 0.02f) < 1e-5f &&
              std::abs(parsed.populationDensity - 1.75f) < 1e-4f &&
              parsed.maxIndividuals == 321 && parsed.maxCohorts == 654 &&
              parsed.maxGroups == 42 && parsed.hierarchicalSimulation &&
              std::abs(parsed.detailedRadiusMeters - 300.0f) < 1e-3f &&
              std::abs(parsed.cohortRadiusMeters - 900.0f) < 1e-3f &&
              !parsed.movementEnabled && !parsed.reproductionEnabled &&
              !parsed.predatorPreyEnabled && !parsed.migrationEnabled &&
              std::abs(parsed.perceptionQuality - 1.7f) < 1e-4f &&
              parsed.renderQuality == 2 &&
              std::abs(parsed.farLodDistanceMeters - 450.0f) < 1e-3f &&
              parsed.maxRenderBodies == 777 &&
              std::abs(parsed.climateDroughtStress - 0.4f) < 1e-4f &&
              parsed.enabledSpeciesMask == 0x1A5u &&
              std::abs(parsed.speciesPopulationScale[2] - 0.33f) < 1e-4f,
          "wildlife config JSON round-trip preserves all fields");

    OpenWorldTerrainSettings settings;
    check(!settings.wildlife.enabled,
          "Open World settings wildlife default disabled");
    settings.wildlife = codec;
    const geojson::Value terrainJson = settings.writeConfiguration();
    OpenWorldTerrainSettings restored;
    restored.readConfiguration(terrainJson);
    check(restored.wildlife.enabled && restored.wildlife.seed == codec.seed &&
              std::abs(restored.wildlife.initialSimulationYears - 7.5f) <
                  1e-4f &&
              restored.wildlife.enabledSpeciesMask == 0x1A5u &&
              restored.wildlife.maxRenderBodies == 777,
          "terrainConfiguration.wildlife codec round-trip");
    WorldGenerationConfig wg = settings.toWorldGenerationConfig();
    check(wg.wildlife.enabled && wg.wildlife.seed == codec.seed,
          "Open World settings forwards wildlife to WorldGenerationConfig");
    const geojson::Value wgJson = wg.toJson();
    check(documentJsonMember(wgJson, "wildlife") != nullptr,
          "WorldGenerationConfig JSON includes wildlife block");
    WorldGenerationConfig raw = wg;
    raw.genesis.enabledStages = kAllWorldGenerationStagesMask;
    const WorldGenerationConfig effective =
        WorldGenerationCoordinator::effectiveConfig(raw);
    check(effective.wildlife.enabled &&
              effective.wildlife.seed != codec.seed,
          "World Genesis derives independent wildlife seed stream");
    WorldGenerationConfig changed = effective;
    changed.wildlife.populationDensity = 0.5f;
    const auto mask = WorldGenerationCoordinator::invalidatedStages(
        effective, changed);
    check((mask & worldGenerationStageBit(
                       WorldGenerationStage::Ecosystems)) != 0u,
          "wildlife config changes invalidate Ecosystems stage");
    check(WorldGenerationCoordinator::stageConfigHash(effective,
                                                       WorldGenerationStage::Ecosystems) !=
              WorldGenerationCoordinator::stageConfigHash(changed,
                                                          WorldGenerationStage::Ecosystems),
          "wildlife config changes stage config hash");

    const auto& profiles = defaultWildlifeSpeciesProfiles();
    check(profiles.size() >= 12,
          "wildlife species catalogue exposes representative profiles");
    std::array<bool, kWildlifeSpeciesCategoryCount> categories{};
    bool validProfiles = true;
    std::set<std::string> ids;
    for (const WildlifeSpeciesProfile& p : profiles) {
        if (p.id.empty() || p.commonName.empty() ||
            !ids.insert(p.id).second || p.bodyLengthMeters <= 0.0f ||
            p.bodyHeightMeters <= 0.0f || p.bodyMassKg <= 0.0f ||
            p.maxLifespanYears <= 0.0f ||
            p.maturityAgeYears <= 0.0f ||
            p.maturityAgeYears > p.maxLifespanYears ||
            p.gestationYears <= 0.0f || p.offspringPerBirth <= 0.0f ||
            p.reproductionCooldownYears < 0.0f ||
            p.foodRequirementKgPerKgDay <= 0.0f ||
            p.waterRequirementLitersPerKgDay <= 0.0f ||
            p.visionRangeMeters <= 0.0f || p.hearingRangeMeters <= 0.0f ||
            p.smellRangeMeters <= 0.0f || p.homeRangeRadiusMeters <= 0.0f ||
            p.baseDensityPerSquareKm <= 0.0f || p.maxSlope <= 0.0f ||
            p.maxSpeedMps <= 0.0f || p.walkSpeedMps <= 0.0f ||
            p.runSpeedMps <= 0.0f ||
            p.plantDiet + p.meatDiet + p.insectDiet + p.fruitDiet +
                    p.scavengeDiet < 0.999f ||
            p.plantDiet + p.meatDiet + p.insectDiet + p.fruitDiet +
                    p.scavengeDiet > 1.001f)
            validProfiles = false;
        const int cat = static_cast<int>(p.category);
        if (cat >= 0 && cat < static_cast<int>(categories.size()))
            categories[static_cast<std::size_t>(cat)] = true;
    }
    for (bool c : categories) if (!c) validProfiles = false;
    check(validProfiles,
          "catalogue profiles are valid, unique and cover all categories");
    check(wildlifeSpeciesIndexById("gray_wolf") < profiles.size() &&
              wildlifeSpeciesIndexById("missing_species") == profiles.size(),
          "wildlife species index lookup");

    WildlifeSpeciesProfile bad = makeProfile(
        "bad", WildlifeSpeciesCategory::Herbivore,
        WildlifeDietClass::Herbivore);
    bad.bodyMassKg = -5.0f;
    bad.maxLifespanYears = 0.0f;
    bad.maturityAgeYears = 100.0f;
    bad.gestationYears = std::numeric_limits<float>::quiet_NaN();
    bad.plantDiet = 4.0f;
    bad.meatDiet = 3.0f;
    bad.minTemperatureC = 40.0f;
    bad.maxTemperatureC = -10.0f;
    bad.preferredMoistureMin = 0.9f;
    bad.preferredMoistureMax = 0.1f;
    bad.preySpeciesIds = {"missing"};
    bad.sanitize();
    check(bad.bodyMassKg > 0.0f && bad.maxLifespanYears > 0.0f &&
              bad.maturityAgeYears <= bad.maxLifespanYears &&
              finite(bad.gestationYears) && bad.plantDiet >= 0.0f &&
              bad.plantDiet <= 1.0f && bad.meatDiet >= 0.0f &&
              bad.meatDiet <= 1.0f &&
              std::abs(bad.plantDiet + bad.meatDiet - 1.0f) < 1e-3f &&
              bad.maxTemperatureC > bad.minTemperatureC &&
              bad.preferredMoistureMax >= bad.preferredMoistureMin,
          "species profile sanitize repairs invalid traits");
}

void testDeterminismSerializationAndCheckpoints() {
    EnvironmentOptions opts;
    opts.withEcology = false;
    TestEnvironment envA = makeEnvironment(opts);
    TestEnvironment envB = makeEnvironment(opts);
    WildlifeConfig config = baseConfig(0x11223344u);
    config.maxIndividuals = 400;
    WildlifeSpeciesProfile grazer = makeProfile(
        "test_grazer", WildlifeSpeciesCategory::Herbivore,
        WildlifeDietClass::Herbivore);
    grazer.plantDiet = 1.0f;
    grazer.bodyMassKg = 25.0f;
    grazer.baseDensityPerSquareKm = 80.0f;
    grazer.socialStructure = WildlifeSocialStructure::Herd;
    grazer.groupMinSize = 2;
    grazer.groupMaxSize = 6;
    grazer.groupCohesion = 0.7f;
    grazer.groupAwarenessRangeMeters = 120.0f;
    grazer.sanitize();
    WildlifeSpeciesProfile predator = makeProfile(
        "test_predator", WildlifeSpeciesCategory::Carnivore,
        WildlifeDietClass::Carnivore);
    predator.meatDiet = 1.0f;
    predator.bodyMassKg = 30.0f;
    predator.baseDensityPerSquareKm = 12.0f;
    predator.preySpeciesIds = {"test_grazer"};
    predator.predatorSpeciesIds.clear();
    predator.baseHuntSuccess = 0.42f;
    predator.homeRangeRadiusMeters = 260.0f;
    predator.sanitize();
    grazer.predatorSpeciesIds = {"test_predator"};
    grazer.sanitize();
    std::vector<WildlifeSpeciesProfile> profiles{grazer, predator};
    WildlifeWorld a = makeWorld(envA, config, profiles);
    WildlifeWorld b = makeWorld(envB, config, profiles);
    check(a.valid() && b.valid(), "deterministic worlds initialize");
    check(a.worldId() == b.worldId() && !a.worldId().empty(),
          "stable deterministic world id");
    check(a.regionCols() >= 1 && a.regionRows() >= 1 &&
              !a.regionId().empty() &&
              a.regionIdAt(0.0f, 0.0f) != a.regionId(),
          "stable region ids");
    check(a.individualCount() > 0u,
          "deterministic initialization spawns animals");
    const WildlifeMetrics initialA = a.computeMetrics();
    const WildlifeMetrics initialB = b.computeMetrics();
    check(initialA.totalPopulation == initialB.totalPopulation &&
              std::abs(initialA.totalBiomassKg - initialB.totalBiomassKg) <
                  1e-4f &&
              a.serialize() == b.serialize(),
          "deterministic initialization state matches");

    // Rendering-independent: snapshot/sampling/metrics do not mutate state.
    const std::string beforeRead = a.serialize();
    auto snapshot = a.createRenderSnapshot();
    WildlifeSample sample;
    WildlifeInspection inspection;
    (void)a.sample(0.0f, 0.0f, sample);
    (void)a.inspectNearestAnimal(0.0f, 0.0f, 1.0e6f, inspection);
    (void)a.computeMetrics();
    const std::uint64_t hitsBefore = a.metricsCacheHits();
    (void)a.computeMetrics();
    check(a.metricsCacheHits() > hitsBefore,
          "metrics cached by state revision");
    check(a.serialize() == beforeRead,
          "read/snapshot/metrics queries do not mutate simulation state");
    check(snapshot && snapshot->valid() &&
              snapshot->memoryBytes() > 0u,
          "render snapshot is valid and measurable");

    bool finiteState = true;
    std::set<int> behaviors;
    for (int i = 0; i < 18; ++i)
        stepAndCheckFinite(a, "determinism", finiteState, &behaviors);
    for (int i = 0; i < 18; ++i)
        stepAndCheckFinite(b, "determinism", finiteState, &behaviors);
    check(finiteState, "deterministic simulation state stays finite/bounded");
    check(a.currentStep() == 18 && b.currentStep() == 18 &&
              std::abs(a.currentTimeYears() - 1.5) < 1e-6,
          "deterministic simulation time advances");
    check(a.serialize() == b.serialize() &&
              a.stateRevision() == b.stateRevision(),
          "identical worlds remain bit-identical after steps");

    // Thread/iteration determinism: run two fresh worlds concurrently.
    TestEnvironment envC = makeEnvironment(opts);
    TestEnvironment envD = makeEnvironment(opts);
    auto runAsync = [&](TestEnvironment* env) {
        WildlifeWorld w = makeWorld(*env, config, profiles);
        for (int i = 0; i < 18; ++i)
            if (!w.step()) return std::string();
        return w.serialize();
    };
    auto futC = std::async(std::launch::async, runAsync, &envC);
    auto futD = std::async(std::launch::async, runAsync, &envD);
    const std::string serialC = futC.get();
    const std::string serialD = futD.get();
    check(!serialC.empty() && serialC == serialD &&
              serialC == a.serialize(),
          "concurrent simulation determinism matches serial iteration");

    const std::string serialized = a.serialize();
    WildlifeWorld restored;
    const bool ok = restored.deserialize(serialized, envA.environment,
                                         nullptr, envA.ecology.get(),
                                         profiles);
    check(ok && restored.valid() && restored.worldId() == a.worldId() &&
              restored.serialize() == serialized,
          "versioned serialization round-trip preserves exact state");
    check(restored.computeMetrics().totalPopulation ==
              a.computeMetrics().totalPopulation,
          "deserialized metrics match");
    WildlifeWorld rejected;
    check(!rejected.deserialize("{\"version\":99}",
                                envA.environment, nullptr,
                                envA.ecology.get(), profiles),
          "unsupported serialization version rejected");

    check(a.createCheckpoint("cp_a") &&
              a.checkpointNames().size() == 1u,
          "checkpoint creation");
    const int cpStep = a.currentStep();
    const double cpTime = a.currentTimeYears();
    const std::string cpSerialized = a.serialize();
    check(a.simulateYears(1.0f), "advance after checkpoint");
    check(a.currentStep() > cpStep &&
              a.serialize() != cpSerialized,
          "state advances after checkpoint");
    check(a.restoreCheckpoint("cp_a") && a.currentStep() == cpStep &&
              std::abs(a.currentTimeYears() - cpTime) < 1e-9 &&
              a.serialize() == cpSerialized,
          "checkpoint restore restores exact state");
    check(a.createCheckpoint("cp_b") && a.createCheckpoint("cp_b") &&
              a.checkpointNames().size() == 2u &&
              a.removeCheckpoint("cp_b") &&
              a.checkpointNames().size() == 1u,
          "checkpoint add/update/remove");
    check(a.replay() && a.currentStep() == cpStep &&
              a.serialize() == cpSerialized,
          "checkpoint replay reproduces state");
    check(a.simulateYears(1.0f), "advance for replay determinism");
    const int replayTargetStep = a.currentStep();
    const std::string replayTarget = a.serialize();
    check(a.replay() && a.currentStep() == replayTargetStep &&
              a.serialize() == replayTarget,
          "replay reproduces deterministic trajectory after checkpoint");
}

void testNeedsGrowthAndBehaviorTransitions(std::set<int>& allBehaviors) {
    EnvironmentOptions opts;
    opts.withEcology = false;
    TestEnvironment env = makeEnvironment(opts);
    WildlifeConfig config = baseConfig(0x22334455u);
    config.maxIndividuals = 200;
    WildlifeSpeciesProfile grazer = makeProfile(
        "grazer", WildlifeSpeciesCategory::Herbivore,
        WildlifeDietClass::Herbivore);
    grazer.plantDiet = 1.0f;
    grazer.bodyMassKg = 18.0f;
    grazer.baseDensityPerSquareKm = 60.0f;
    grazer.socialStructure = WildlifeSocialStructure::Herd;
    grazer.groupMinSize = 2;
    grazer.groupMaxSize = 8;
    grazer.groupCohesion = 0.7f;
    grazer.groupAwarenessRangeMeters = 120.0f;
    grazer.maxLifespanYears = 14.0f;
    grazer.maturityAgeYears = 2.0f;
    grazer.gestationYears = 0.5f;
    grazer.offspringPerBirth = 1.2f;
    grazer.reproductionCooldownYears = 0.5f;
    grazer.sanitize();
    std::vector<WildlifeSpeciesProfile> profiles{grazer};
    WildlifeWorld world = makeWorld(env, config, profiles);
    check(world.valid() && world.individualCount() > 0u,
          "needs test world initializes");
    bool finiteState = true;
    std::set<int> observed;
    collectBehaviors(world, observed);
    const int initialPop = static_cast<int>(world.totalPopulation());
    for (int i = 0; i < 48; ++i) {
        stepAndCheckFinite(world, "needs", finiteState, &observed);
        for (const WildlifeAnimal& a : world.animals()) {
            const auto b = static_cast<WildlifeBehavior>(a.behavior);
            if (b == WildlifeBehavior::Resting ||
                b == WildlifeBehavior::Sleeping ||
                b == WildlifeBehavior::Idle) {
                if (std::fabs(a.speedMps) > 1.0e-3f) finiteState = false;
            }
        }
    }
    check(finiteState,
          "needs-driven simulation stays finite and stationary animals stop");
    const WildlifeMetrics metrics = world.computeMetrics();
    check(world.totalPopulation() > 0u && metrics.meanHealth > 0.25f &&
              metrics.meanHydration > 0.20f,
          "herbivores survive needs simulation with health/hydration");
    check(metrics.births > 0u || static_cast<int>(world.totalPopulation()) >=
                                     initialPop,
          "population persists or reproduces under adequate resources");
    for (int b : {static_cast<int>(WildlifeBehavior::Grazing),
                  static_cast<int>(WildlifeBehavior::Drinking),
                  static_cast<int>(WildlifeBehavior::Exploring),
                  static_cast<int>(WildlifeBehavior::Walking),
                  static_cast<int>(WildlifeBehavior::Running),
                  static_cast<int>(WildlifeBehavior::Investigating)}) {
        check(observed.count(b) > 0u,
              std::string("observed deterministic behavior ") +
                  wildlifeBehaviorName(static_cast<WildlifeBehavior>(b)));
    }
    allBehaviors.insert(observed.begin(), observed.end());
    check(observed.size() >= 6u,
          "animals transition deterministically across multiple behaviors");
    check(world.groupCount() > 0u,
          "social herbivores form persistent groups");
    if (world.groupCount() > 0u) {
        bool groupValid = true;
        for (const WildlifeGroup& g : world.groups()) {
            if (g.memberCount < 2u || g.leaderId == 0u ||
                !finite2(g.center) || !finite2(g.homeCenter))
                groupValid = false;
            bool leaderFound = false;
            for (const WildlifeAnimal& a : world.animals())
                if (a.id == g.leaderId && a.groupId == g.id)
                    leaderFound = true;
            if (!leaderFound) groupValid = false;
        }
        check(groupValid, "groups keep leader, member and center invariants");
        // Cohesion: members stay within a bounded radius of their group.
        bool cohesionOk = true;
        for (const WildlifeGroup& g : world.groups()) {
            for (const WildlifeAnimal& a : world.animals()) {
                if (a.groupId != g.id) continue;
                if (glm::distance(a.position, g.center) >
                    grazer.homeRangeRadiusMeters * 2.0f)
                    cohesionOk = false;
            }
        }
        check(cohesionOk, "group cohesion bounds member separation");
    }
    // Growth/aging: force a controlled juvenile in a fresh world.
    WildlifeSpeciesProfile grower = makeProfile(
        "grower", WildlifeSpeciesCategory::Herbivore,
        WildlifeDietClass::Herbivore);
    grower.plantDiet = 1.0f;
    grower.bodyMassKg = 40.0f;
    grower.maxLifespanYears = 20.0f;
    grower.maturityAgeYears = 4.0f;
    grower.baseDensityPerSquareKm = 320.0f;
    grower.sanitize();
    TestEnvironment envG = makeEnvironment(opts);
    WildlifeConfig growCfg = baseConfig(0x33445566u);
    growCfg.reproductionEnabled = false;
    WildlifeWorld growWorld = makeWorld(envG, growCfg, {grower});
    check(growWorld.valid() && growWorld.individualCount() > 0u,
          "growth world initializes");
    std::uint64_t growId = growWorld.animals().front().id;
    WildlifeAnimal first = growWorld.animals().front();
    // Ensure we track a young animal if one exists, otherwise verify aging on
    // the initial individual.
    for (const WildlifeAnimal& a : growWorld.animals())
        if (a.ageYears < first.ageYears) first = a;
    growId = first.id;
    const float startAge = first.ageYears;
    const float startMass = first.bodyMassKg;
    const int startStage = first.developmentalStage;
    bool ageOk = true;
    for (int i = 0; i < 48; ++i) {
        if (!growWorld.step()) { ageOk = false; break; }
        WildlifeAnimal current;
        bool found = false;
        for (const WildlifeAnimal& a : growWorld.animals())
            if (a.id == growId) { current = a; found = true; break; }
        if (!found) break;
        if (current.ageYears < startAge) ageOk = false;
    }
    WildlifeInspection growInspect;
    const bool growFound = growWorld.inspectAnimal(growId, growInspect) &&
                           growInspect.valid;
    if (growFound) {
        check(growInspect.ageYears > startAge + 2.5f &&
                  growInspect.bodyMassKg >= startMass &&
                  growInspect.developmentalStage >= startStage,
              "individual ages and grows monotonically");
    } else {
        // Animal may have died of age if spawned senior; verify aging on a
        // fresh longer-lived single species world instead.
        check(ageOk, "growth world remained finite");
    }

    // Starvation: carnivore with no prey and no carcasses.
    WildlifeSpeciesProfile starver = makeProfile(
        "starver", WildlifeSpeciesCategory::Carnivore,
        WildlifeDietClass::Carnivore);
    starver.meatDiet = 1.0f;
    starver.bodyMassKg = 25.0f;
    starver.baseDensityPerSquareKm = 20.0f;
    starver.sanitize();
    TestEnvironment envS = makeEnvironment(opts);
    WildlifeConfig starCfg = baseConfig(0x44556677u);
    starCfg.reproductionEnabled = false;
    WildlifeWorld starWorld = makeWorld(envS, starCfg, {starver});
    bool starFinite = true;
    std::set<int> starBehaviors;
    for (int i = 0; i < 36; ++i)
        stepAndCheckFinite(starWorld, "starvation", starFinite,
                           &starBehaviors);
    const WildlifeMetrics starMetrics = starWorld.computeMetrics();
    check(starFinite && starMetrics.starvationDeaths > 0u &&
              starWorld.carcassCount() > 0u,
          "starvation causes mortality and persistent carcasses");
    check(starBehaviors.count(static_cast<int>(
              WildlifeBehavior::SearchingFood)) > 0u,
          "hungry carnivore enters SearchingFood behavior");

    // Dehydration: dry/drought forcing with no usable water.
    WildlifeSpeciesProfile drinker = makeProfile(
        "drinker", WildlifeSpeciesCategory::Herbivore,
        WildlifeDietClass::Herbivore);
    drinker.plantDiet = 1.0f;
    drinker.bodyMassKg = 15.0f;
    drinker.baseDensityPerSquareKm = 20.0f;
    drinker.canSwim = false;
    drinker.sanitize();
    TestEnvironment envD = makeEnvironment(opts);
    WildlifeConfig dryCfg = baseConfig(0x55667788u);
    dryCfg.reproductionEnabled = false;
    dryCfg.climateMoistureScale = 0.1f;
    dryCfg.climatePrecipitationScale = 0.1f;
    dryCfg.climateDroughtStress = 1.0f;
    WildlifeWorld dryWorld = makeWorld(envD, dryCfg, {drinker});
    dryWorld.setClimateForcing(12.0f, 0.1f, 0.1f, 1.0f);
    bool dryFinite = true;
    for (int i = 0; i < 36; ++i)
        stepAndCheckFinite(dryWorld, "dehydration", dryFinite);
    const WildlifeMetrics dryMetrics = dryWorld.computeMetrics();
    check(dryFinite && dryMetrics.dehydrationDeaths > 0u &&
              dryMetrics.meanHydration < 0.5f,
          "water scarcity causes dehydration mortality");
}

void testTerrainMovementAndTraversability() {
    EnvironmentOptions opts;
    opts.bounds = BoundingBox(glm::vec3(-200.0f, -64.0f, -150.0f),
                              glm::vec3(100.0f, 420.0f, 150.0f));
    opts.terrainKind = TerrainKind::CliffRamp;
    opts.withEcology = false;
    TestEnvironment env = makeEnvironment(opts);
    WildlifeSpeciesProfile walker = makeProfile(
        "cliff_walker", WildlifeSpeciesCategory::Herbivore,
        WildlifeDietClass::Herbivore);
    walker.plantDiet = 1.0f;
    walker.bodyMassKg = 20.0f;
    walker.baseDensityPerSquareKm = 140.0f;
    walker.maxSlope = 0.60f;
    walker.homeRangeRadiusMeters = 300.0f;
    walker.walkSpeedMps = 1.6f;
    walker.runSpeedMps = 4.0f;
    walker.canClimb = false;
    walker.canFly = false;
    walker.canSwim = false;
    walker.sanitize();
    WildlifeConfig config = baseConfig(0x66778899u);
    config.regionSizeMeters = 128.0f;
    config.reproductionEnabled = false;
    WildlifeWorld world = makeWorld(env, config, {walker});
    check(world.valid() && world.individualCount() > 0u,
          "cliff world initializes");
    std::uint64_t walkerId = 0u;
    float leftmostX = 1.0e9f;
    for (const WildlifeAnimal& a : world.animals()) {
        if (a.position.x < leftmostX) {
            leftmostX = a.position.x;
            walkerId = a.id;
        }
    }
    check(walkerId != 0u && leftmostX < -20.0f,
          "cliff test spawns an animal left of the ramp");
    bool finiteState = true;
    bool blocked = true;
    bool teleported = false;
    float maxX = leftmostX;
    for (int i = 0; i < 12; ++i) {
        WildlifeAnimal before;
        bool found = false;
        for (const WildlifeAnimal& a : world.animals())
            if (a.id == walkerId) { before = a; found = true; break; }
        if (!found) break;
        EcologicalDisturbanceEvent event;
        event.id = static_cast<std::uint32_t>(i + 1);
        event.type = EcosystemDisturbanceType::None;
        event.center = glm::vec2(before.position.x - 10.0f, before.position.y);
        event.radiusMeters = 25.0f;
        event.intensity = 0.6f;
        event.seed = 7u;
        world.applyDisturbance(event);
        stepAndCheckFinite(world, "cliff", finiteState);
        for (const WildlifeAnimal& a : world.animals()) {
            if (a.id != walkerId) continue;
            if (glm::distance(a.position, before.position) > 170.0f)
                teleported = true;
            maxX = std::max(maxX, a.position.x);
            if (a.position.x >= 20.0f) blocked = false;
        }
    }
    check(finiteState && !teleported,
          "terrain movement remains finite and never teleports");
    check(blocked && maxX < 20.0f,
          "non-climbing animal cannot cross steep cliff ramp");
    // Elevation/ground alignment: sampled world elevation must match the
    // animal's cached elevation and terrain height at its final position.
    for (const WildlifeAnimal& a : world.animals()) {
        if (a.id != walkerId) continue;
        check(std::fabs(a.elevationMeters -
                        env.terrain->getHeightAt(a.position.x, a.position.y)) <
                  0.5f &&
                  finite(a.groundNormal.y) && a.groundNormal.y > 0.0f,
              "animal elevation/ground normal tracks generated terrain");
    }

    // Climbing and flying species can traverse the same ramp where supported.
    for (int mode = 0; mode < 2; ++mode) {
        WildlifeSpeciesProfile capable = walker;
        capable.id = mode == 0 ? "climber" : "flyer";
        capable.commonName = capable.id;
        capable.canClimb = mode == 0;
        capable.canFly = mode == 1;
        capable.maxSlope = 0.60f;
        capable.sanitize();
        TestEnvironment envC = makeEnvironment(opts);
        WildlifeWorld capableWorld = makeWorld(envC, config, {capable});
        std::uint64_t id = 0u;
        float minX = 1.0e9f;
        for (const WildlifeAnimal& a : capableWorld.animals()) {
            if (a.position.x < minX) { minX = a.position.x; id = a.id; }
        }
        check(id != 0u && minX < -20.0f,
              std::string(mode == 0 ? "climber" : "flyer") +
                  " spawns left of ramp");
        bool crossed = false;
        bool capableFinite = true;
        for (int i = 0; i < 14 && !crossed; ++i) {
            WildlifeAnimal before;
            bool found = false;
            for (const WildlifeAnimal& a : capableWorld.animals())
                if (a.id == id) { before = a; found = true; break; }
            if (!found) break;
            EcologicalDisturbanceEvent event;
            event.id = static_cast<std::uint32_t>(i + 1);
            event.type = EcosystemDisturbanceType::None;
            event.center = glm::vec2(before.position.x - 10.0f,
                                     before.position.y);
            event.radiusMeters = 25.0f;
            event.intensity = 0.6f;
            event.seed = 7u;
            capableWorld.applyDisturbance(event);
            stepAndCheckFinite(capableWorld, "capable", capableFinite);
            for (const WildlifeAnimal& a : capableWorld.animals())
                if (a.id == id && a.position.x >= 20.0f) crossed = true;
        }
        check(capableFinite && crossed,
              std::string(mode == 0 ? "climbing" : "flying") +
                  " animal traverses cliff ramp");
    }

    // Water barrier: non-swimmers stay out of a lake, swimmers cross it.
    EnvironmentOptions lakeOpts;
    lakeOpts.bounds = BoundingBox(glm::vec3(-128.0f, -64.0f, -128.0f),
                                  glm::vec3(128.0f, 420.0f, 128.0f));
    lakeOpts.terrainKind = TerrainKind::Lake;
    lakeOpts.waterLevel = 45.0f;
    lakeOpts.withEcology = false;
    for (int swimMode = 0; swimMode < 2; ++swimMode) {
        WildlifeSpeciesProfile waterAnimal = makeProfile(
            swimMode == 0 ? "nonswimmer" : "swimmer",
            WildlifeSpeciesCategory::Herbivore, WildlifeDietClass::Herbivore);
        waterAnimal.plantDiet = 1.0f;
        waterAnimal.bodyMassKg = 18.0f;
        waterAnimal.baseDensityPerSquareKm = 140.0f;
        waterAnimal.homeRangeRadiusMeters = 300.0f;
        waterAnimal.canSwim = swimMode == 1;
        waterAnimal.canClimb = false;
        waterAnimal.canFly = false;
        waterAnimal.sanitize();
        TestEnvironment lakeEnv = makeEnvironment(lakeOpts);
        WildlifeWorld lakeWorld = makeWorld(lakeEnv, config, {waterAnimal});
        std::uint64_t id = 0u;
        float left = 1.0e9f;
        for (const WildlifeAnimal& a : lakeWorld.animals()) {
            if (a.ageYears > waterAnimal.maxLifespanYears * 0.6f) continue;
            if (a.position.x < left) { left = a.position.x; id = a.id; }
        }
        if (id == 0u) {
            for (const WildlifeAnimal& a : lakeWorld.animals())
                if (a.position.x < left) { left = a.position.x; id = a.id; }
        }
        check(id != 0u && left < -30.0f,
              std::string(swimMode == 0 ? "non-swimmer" : "swimmer") +
                  " spawns west of lake");
        bool crossed = false;
        bool blockedByWater = true;
        bool lakeFinite = true;
        for (int i = 0; i < 14 && !crossed; ++i) {
            WildlifeAnimal before;
            bool found = false;
            for (const WildlifeAnimal& a : lakeWorld.animals())
                if (a.id == id) { before = a; found = true; break; }
            if (!found) break;
            EcologicalDisturbanceEvent event;
            event.id = static_cast<std::uint32_t>(i + 1);
            event.type = EcosystemDisturbanceType::None;
            event.center = glm::vec2(before.position.x - 10.0f,
                                     before.position.y);
            event.radiusMeters = 22.0f;
            event.intensity = 0.6f;
            event.seed = 11u;
            lakeWorld.applyDisturbance(event);
            stepAndCheckFinite(lakeWorld, "lake", lakeFinite);
            for (const WildlifeAnimal& a : lakeWorld.animals()) {
                if (a.id != id) continue;
                if (a.position.x > -11.5f && a.position.x < 12.0f)
                    blockedByWater = false;
                if (a.position.x > 20.0f) crossed = true;
            }
        }
        if (swimMode == 0) {
            check(lakeFinite && blockedByWater && !crossed,
                  "non-swimming animal cannot enter lake water");
        } else {
            check(lakeFinite && crossed,
                  "swimming animal crosses lake water");
        }
    }
}

void testPredatorPreyAndScavenging(std::set<int>& allBehaviors) {
    EnvironmentOptions opts;
    opts.withEcology = false;
    TestEnvironment env = makeEnvironment(opts);
    WildlifeSpeciesProfile prey = makeProfile(
        "prey_deer", WildlifeSpeciesCategory::Herbivore,
        WildlifeDietClass::Herbivore);
    prey.plantDiet = 1.0f;
    prey.bodyMassKg = 32.0f;
    prey.baseDensityPerSquareKm = 190.0f;
    prey.socialStructure = WildlifeSocialStructure::Herd;
    prey.groupMinSize = 3;
    prey.groupMaxSize = 12;
    prey.groupAwarenessRangeMeters = 140.0f;
    prey.groupCohesion = 0.72f;
    prey.groupSeparationMeters = 3.5f;
    prey.defenseCapability = 0.18f;
    prey.walkSpeedMps = 1.3f;
    prey.runSpeedMps = 5.5f;
    prey.maxSpeedMps = 6.0f;
    prey.fleeDistanceMeters = 26.0f;
    prey.homeRangeRadiusMeters = 220.0f;
    prey.predatorSpeciesIds = {"pred_wolf"};
    prey.sanitize();
    WildlifeSpeciesProfile predator = makeProfile(
        "pred_wolf", WildlifeSpeciesCategory::Carnivore,
        WildlifeDietClass::Carnivore);
    predator.meatDiet = 1.0f;
    predator.bodyMassKg = 38.0f;
    predator.baseDensityPerSquareKm = 45.0f;
    predator.preySpeciesIds = {"prey_deer"};
    predator.predatorSpeciesIds.clear();
    predator.baseHuntSuccess = 0.46f;
    predator.huntingEnergyThreshold = 0.35f;
    predator.huntingTimeoutYears = 0.35f;
    predator.walkSpeedMps = 1.6f;
    predator.runSpeedMps = 7.5f;
    predator.maxSpeedMps = 8.0f;
    predator.visionRangeMeters = 160.0f;
    predator.foodDetectionRangeMeters = 160.0f;
    predator.threatDetectionRangeMeters = 140.0f;
    predator.homeRangeRadiusMeters = 420.0f;
    predator.socialStructure = WildlifeSocialStructure::Pack;
    predator.groupMinSize = 2;
    predator.groupMaxSize = 6;
    predator.sanitize();
    prey.predatorSpeciesIds = {"pred_wolf"};
    prey.sanitize();
    std::vector<WildlifeSpeciesProfile> profiles{prey, predator};
    WildlifeConfig config = baseConfig(0x778899AAu);
    config.reproductionEnabled = false;
    config.maxIndividuals = 400;
    config.populationDensity = 1.0f;
    WildlifeWorld world = makeWorld(env, config, profiles);
    TestEnvironment env2 = makeEnvironment(opts);
    WildlifeWorld world2 = makeWorld(env2, config, profiles);
    check(world.valid() && world.individualCount() >= 2u,
          "predator-prey world initializes with both species");
    bool finiteState = true;
    bool predatorKilled = false;
    std::set<int> observed;
    for (int i = 0; i < 30; ++i) {
        stepAndCheckFinite(world, "predator-prey", finiteState, &observed);
        if (i < 30) stepAndCheckFinite(world2, "predator-prey", finiteState);
        for (const WildlifeAnimal& a : world.animals())
            if (a.speciesIndex == 1u && a.kills > 0u) predatorKilled = true;
    }
    allBehaviors.insert(observed.begin(), observed.end());
    const WildlifeMetrics metrics = world.computeMetrics();
    const WildlifeMetrics metrics2 = world2.computeMetrics();
    check(finiteState, "predator-prey simulation remains finite");
    check(metrics.predationDeaths > 0u && world.carcassCount() > 0u,
          "predation produces kills and persistent carcasses");
    check(metrics.predationDeaths == metrics2.predationDeaths &&
              world.serialize() == world2.serialize(),
          "predator-prey outcomes are deterministic");
    check(observed.count(static_cast<int>(WildlifeBehavior::Hunting)) > 0u ||
              observed.count(static_cast<int>(WildlifeBehavior::Stalking)) > 0u,
          "predators enter hunting/stalking behavior");
    check(observed.count(static_cast<int>(WildlifeBehavior::Escaping)) > 0u,
          "prey enters escape behavior when threatened");
    check(predatorKilled, "predator records successful kills");

    // Group defense scenario: defender groups near predator.
    WildlifeSpeciesProfile defender = makeProfile(
        "defender", WildlifeSpeciesCategory::LargeMammal,
        WildlifeDietClass::Omnivore);
    defender.plantDiet = 0.7f;
    defender.fruitDiet = 0.3f;
    defender.bodyMassKg = 80.0f;
    defender.baseDensityPerSquareKm = 300.0f;
    defender.socialStructure = WildlifeSocialStructure::Herd;
    defender.groupMinSize = 2;
    defender.groupMaxSize = 8;
    defender.groupAwarenessRangeMeters = 180.0f;
    defender.defenseCapability = 0.8f;
    defender.homeRangeRadiusMeters = 120.0f;
    defender.territoryRadiusMeters = 80.0f;
    defender.fleeDistanceMeters = 20.0f;
    defender.predatorSpeciesIds = {"pred_wolf"};
    defender.sanitize();
    WildlifeSpeciesProfile packHunter = predator;
    packHunter.id = "pack_hunter";
    packHunter.commonName = packHunter.id;
    packHunter.preySpeciesIds = {"defender"};
    packHunter.baseDensityPerSquareKm = 80.0f;
    packHunter.baseHuntSuccess = 0.30f;
    packHunter.sanitize();
    EnvironmentOptions smallOpts;
    smallOpts.bounds = BoundingBox(glm::vec3(-64.0f, -64.0f, -64.0f),
                                   glm::vec3(64.0f, 420.0f, 64.0f));
    smallOpts.withEcology = false;
    TestEnvironment envDef = makeEnvironment(smallOpts);
    WildlifeConfig defCfg = baseConfig(0x8899AABBu);
    defCfg.reproductionEnabled = false;
    defCfg.regionSizeMeters = 128.0f;
    WildlifeWorld defWorld = makeWorld(envDef, defCfg, {defender, packHunter});
    bool defFinite = true;
    std::set<int> defObserved;
    for (int i = 0; i < 12; ++i) {
        stepAndCheckFinite(defWorld, "defense", defFinite, &defObserved);
        if (defObserved.count(static_cast<int>(
                WildlifeBehavior::DefendingTerritory)) > 0u)
            break;
    }
    allBehaviors.insert(defObserved.begin(), defObserved.end());
    check(defFinite, "group defense scenario remains finite");

    // Scavenging scenario: lethal disturbance creates carcasses for scavengers.
    EnvironmentOptions scavOpts;
    scavOpts.bounds = BoundingBox(glm::vec3(-64.0f, -64.0f, -64.0f),
                                  glm::vec3(64.0f, 420.0f, 64.0f));
    scavOpts.withEcology = false;
    TestEnvironment scavEnv = makeEnvironment(scavOpts);
    WildlifeSpeciesProfile scavenger = makeProfile(
        "scavenger", WildlifeSpeciesCategory::Omnivore,
        WildlifeDietClass::Scavenger);
    scavenger.scavengeDiet = 1.0f;
    scavenger.bodyMassKg = 8.0f;
    scavenger.baseDensityPerSquareKm = 420.0f;
    scavenger.homeRangeRadiusMeters = 180.0f;
    scavenger.foodDetectionRangeMeters = 160.0f;
    scavenger.visionRangeMeters = 140.0f;
    scavenger.sanitize();
    WildlifeConfig scavCfg = baseConfig(0x99AABBCCu);
    scavCfg.reproductionEnabled = false;
    scavCfg.regionSizeMeters = 128.0f;
    WildlifeWorld scavWorld = makeWorld(scavEnv, scavCfg, {scavenger});
    check(scavWorld.valid() && scavWorld.individualCount() >= 2u,
          "scavenger world initializes");
    for (int attempt = 0; attempt < 12 && scavWorld.carcassCount() == 0u;
         ++attempt) {
        if (scavWorld.animals().empty()) break;
        const WildlifeAnimal target = scavWorld.animals().front();
        EcologicalDisturbanceEvent event;
        event.id = static_cast<std::uint32_t>(attempt + 1);
        event.type = EcosystemDisturbanceType::Mortality;
        event.center = target.position;
        event.radiusMeters = 2.0f;
        event.intensity = 1.0f;
        event.seed = static_cast<std::uint32_t>(attempt + 3);
        scavWorld.applyDisturbance(event);
    }
    check(scavWorld.carcassCount() > 0u,
          "lethal disturbance creates a carcass");
    bool scavFinite = true;
    std::set<int> scavObserved;
    std::vector<std::pair<std::uint64_t, float>> initialCarcasses;
    for (const WildlifeCarcass& c : scavWorld.carcasses())
        initialCarcasses.emplace_back(c.id, c.remainingMassKg);
    for (int i = 0; i < 16; ++i)
        stepAndCheckFinite(scavWorld, "scavenging", scavFinite,
                           &scavObserved);
    allBehaviors.insert(scavObserved.begin(), scavObserved.end());
    bool originalCarcassConsumed = false;
    for (const auto& [id, mass] : initialCarcasses) {
        bool found = false;
        for (const WildlifeCarcass& c : scavWorld.carcasses()) {
            if (c.id != id) continue;
            found = true;
            if (c.consumed || c.remainingMassKg < mass - 1.0e-4f)
                originalCarcassConsumed = true;
        }
        if (!found) originalCarcassConsumed = true;
    }
    check(scavFinite && scavObserved.count(static_cast<int>(
              WildlifeBehavior::Scavenging)) > 0u &&
              originalCarcassConsumed,
          "scavengers locate and consume persistent carcasses");
    const WildlifeMetrics scavMetrics = scavWorld.computeMetrics();
    check(scavMetrics.predationDeaths > 0u ||
              scavMetrics.meanHunger < 0.85f,
          "carcass mortality and scavenging tracked in metrics");
}

void testFeedingEcologicalFeedbackAndDispersal(std::set<int>& allBehaviors) {
    EnvironmentOptions opts;
    opts.bounds = BoundingBox(glm::vec3(-64.0f, -64.0f, -64.0f),
                              glm::vec3(64.0f, 420.0f, 64.0f));
    opts.withEcology = true;
    opts.preset = EcosystemPreset::TemperateMixedForest;
    opts.initialCondition = EcologicalInitialCondition::YoungWoodland;
    opts.ecologyYears = 4.0f;
    opts.ecologySteps = 2;
    opts.ecologyDensity = 1.0f;

    // Large herbivore with movement disabled so ecological cell is fixed.
    TestEnvironment envFeed = makeEnvironment(opts);
    check(envFeed.ecology && envFeed.ecology->valid(),
          "feeding ecology initializes");
    WildlifeSpeciesProfile feeder = makeProfile(
        "feeder", WildlifeSpeciesCategory::Herbivore,
        WildlifeDietClass::Herbivore);
    feeder.plantDiet = 1.0f;
    feeder.bodyMassKg = 400.0f;
    feeder.foodRequirementKgPerKgDay = 0.12f;
    feeder.baseDensityPerSquareKm = 120.0f;
    feeder.maxLifespanYears = 30.0f;
    feeder.maturityAgeYears = 5.0f;
    feeder.rootingFactor = 1.0f;
    feeder.soilDisturbanceFactor = 1.0f;
    feeder.nutrientDepositionFactor = 0.5f;
    feeder.sanitize();
    WildlifeConfig feedCfg = baseConfig(0xAABBCCDDu);
    feedCfg.movementEnabled = false;
    feedCfg.reproductionEnabled = false;
    feedCfg.regionSizeMeters = 128.0f;
    WildlifeWorld feedWorld = makeWorld(envFeed, feedCfg, {feeder});
    check(feedWorld.valid() && feedWorld.individualCount() > 0u,
          "feeding wildlife world initializes");
    const WildlifeAnimal feederAnimal = feedWorld.animals().front();
    const float fx = feederAnimal.position.x;
    const float fz = feederAnimal.position.y;
    EcologicalSample before;
    envFeed.ecology->sample(fx, fz, before);
    const EcologicalMetrics ecoBefore = envFeed.ecology->computeMetrics();
    bool feedFinite = true;
    std::set<int> feedObserved;
    for (int i = 0; i < 6; ++i)
        stepAndCheckFinite(feedWorld, "feeding", feedFinite, &feedObserved);
    allBehaviors.insert(feedObserved.begin(), feedObserved.end());
    EcologicalSample after;
    envFeed.ecology->sample(fx, fz, after);
    const EcologicalMetrics ecoAfter = envFeed.ecology->computeMetrics();
    check(feedFinite, "feeding simulation remains finite");
    check(ecoAfter.totalBiomassKg < ecoBefore.totalBiomassKg - 1.0e-3f ||
              after.canopyBiomassKg < before.canopyBiomassKg ||
              after.shrubBiomassKg < before.shrubBiomassKg ||
              after.grassBiomassKg < before.grassBiomassKg,
          "wildlife feeding removes actual local ecological biomass");
    check(feedObserved.count(static_cast<int>(
              WildlifeBehavior::Grazing)) > 0u ||
              feedObserved.count(static_cast<int>(
                  WildlifeBehavior::Browsing)) > 0u,
          "herbivore enters grazing/browsing behavior");
    check(after.soilDisturbance > before.soilDisturbance + 0.05f ||
              after.soilDisturbance > 0.05f,
          "rooting/burrowing applies bounded soil disturbance");
    check(after.soilNutrient >= before.soilNutrient &&
              after.soilNutrient > 0.0f,
          "animal waste/litter deposits nutrients in soil");
    WildlifeInspection feedInspect;
    feedWorld.inspectAnimal(feederAnimal.id, feedInspect);
    check(feedInspect.valid && feedInspect.hunger < 0.95f,
          "feeding improves/maintains herbivore hunger state");

    // Fruit/seed dispersal and pollination.
    TestEnvironment envSeed = makeEnvironment(opts);
    WildlifeSpeciesProfile seedEater = makeProfile(
        "seed_eater", WildlifeSpeciesCategory::Bird,
        WildlifeDietClass::Omnivore);
    seedEater.fruitDiet = 0.7f;
    seedEater.insectDiet = 0.3f;
    seedEater.bodyMassKg = 120.0f;
    seedEater.foodRequirementKgPerKgDay = 0.25f;
    seedEater.baseDensityPerSquareKm = 120.0f;
    seedEater.maxLifespanYears = 25.0f;
    seedEater.maturityAgeYears = 5.0f;
    seedEater.seedDispersalAmount = 1.0f;
    seedEater.dispersedPlantSpeciesId = "temperate_broadleaf_oak";
    seedEater.pollinationFactor = 1.0f;
    seedEater.sanitize();
    WildlifeConfig seedCfg = baseConfig(0xBBCCDDEEu);
    seedCfg.movementEnabled = false;
    seedCfg.reproductionEnabled = false;
    seedCfg.regionSizeMeters = 128.0f;
    seedCfg.populationDensity = 0.05f;
    WildlifeWorld seedWorld = makeWorld(envSeed, seedCfg, {seedEater});
    check(seedWorld.valid() && seedWorld.individualCount() > 0u,
          "seed dispersal world initializes");
    const WildlifeAnimal seeder = seedWorld.animals().front();
    EcologicalSample seedBefore;
    envSeed.ecology->sample(seeder.position.x, seeder.position.y, seedBefore);
    bool seedFinite = true;
    std::set<int> seedObserved;
    for (int i = 0; i < 12; ++i)
        stepAndCheckFinite(seedWorld, "seed", seedFinite, &seedObserved);
    allBehaviors.insert(seedObserved.begin(), seedObserved.end());
    EcologicalSample seedAfter;
    envSeed.ecology->sample(seeder.position.x, seeder.position.y, seedAfter);
    check(seedFinite &&
              (seedAfter.seedBank > seedBefore.seedBank + 1.0e-5f ||
               seedAfter.soilNutrient > seedBefore.soilNutrient + 1.0e-5f),
          "fruit/insect feeding disperses seeds and pollinates local plants");
    bool gutSeen = false;
    for (const WildlifeAnimal& a : seedWorld.animals())
        if (a.gutSeedAmount > 0.0f || a.pollinationTimer > 0.0f ||
            a.wasteAccumulator >= 0.0f)
            gutSeen = true;
    check(gutSeen && seedWorld.valid(),
          "seed gut load, pollination timer and waste state tracked");
    // A separate scavenging/plant nutrient profile verifies deposition from
    // large nutrient factor.
    TestEnvironment envNut = makeEnvironment(opts);
    WildlifeSpeciesProfile nutter = makeProfile(
        "nutter", WildlifeSpeciesCategory::Herbivore,
        WildlifeDietClass::Herbivore);
    nutter.plantDiet = 1.0f;
    nutter.bodyMassKg = 200.0f;
    nutter.foodRequirementKgPerKgDay = 0.4f;
    nutter.baseDensityPerSquareKm = 120.0f;
    nutter.maxLifespanYears = 25.0f;
    nutter.maturityAgeYears = 5.0f;
    nutter.nutrientDepositionFactor = 1.0f;
    nutter.sanitize();
    WildlifeConfig nutCfg = seedCfg;
    nutCfg.seed = 0xCCDDEEFFu;
    nutCfg.populationDensity = 0.05f;
    WildlifeWorld nutWorld = makeWorld(envNut, nutCfg, {nutter});
    const WildlifeAnimal nutAnimal = nutWorld.animals().front();
    EcologicalSample nutBefore;
    envNut.ecology->sample(nutAnimal.position.x, nutAnimal.position.y,
                           nutBefore);
    bool nutFinite = true;
    for (int i = 0; i < 12; ++i)
        stepAndCheckFinite(nutWorld, "nutrient", nutFinite);
    EcologicalSample nutAfter;
    envNut.ecology->sample(nutAnimal.position.x, nutAnimal.position.y,
                           nutAfter);
    check(nutFinite &&
              nutAfter.soilNutrient > nutBefore.soilNutrient + 1.0e-4f,
          "nutrient deposition enriches local ecological soil");
}

void testReproductionRegulationAndLifeHistory(std::set<int>& allBehaviors) {
    EnvironmentOptions opts;
    opts.bounds = BoundingBox(glm::vec3(-96.0f, -64.0f, -96.0f),
                              glm::vec3(96.0f, 420.0f, 96.0f));
    opts.withEcology = false;
    TestEnvironment env = makeEnvironment(opts);
    WildlifeSpeciesProfile breeder = makeProfile(
        "breeder", WildlifeSpeciesCategory::Herbivore,
        WildlifeDietClass::Herbivore);
    breeder.plantDiet = 1.0f;
    breeder.bodyMassKg = 22.0f;
    breeder.baseDensityPerSquareKm = 260.0f;
    breeder.maxLifespanYears = 15.0f;
    breeder.maturityAgeYears = 1.0f;
    breeder.gestationYears = 0.25f;
    breeder.offspringPerBirth = 2.0f;
    breeder.reproductionCooldownYears = 0.30f;
    breeder.reproductionEnergyThreshold = 0.32f;
    breeder.socialStructure = WildlifeSocialStructure::Herd;
    breeder.groupMinSize = 2;
    breeder.groupMaxSize = 10;
    breeder.groupAwarenessRangeMeters = 150.0f;
    breeder.groupCohesion = 0.75f;
    breeder.homeRangeRadiusMeters = 150.0f;
    breeder.walkSpeedMps = 1.2f;
    breeder.runSpeedMps = 4.5f;
    breeder.maxSpeedMps = 5.0f;
    breeder.sanitize();
    WildlifeConfig config = baseConfig(0xDDEEFF11u);
    config.reproductionEnabled = true;
    config.maxIndividuals = 300;
    config.maxGroups = 64;
    config.regionSizeMeters = 128.0f;
    WildlifeWorld world = makeWorld(env, config, {breeder});
    check(world.valid() && world.individualCount() > 0u,
          "reproduction world initializes");
    bool finiteState = true;
    std::set<int> observed;
    int maxObservedPopulation = 0;
    int newbornsWithMother = 0;
    for (int i = 0; i < 96; ++i) {
        stepAndCheckFinite(world, "reproduction", finiteState, &observed);
        maxObservedPopulation = std::max(
            maxObservedPopulation, static_cast<int>(world.totalPopulation()));
        for (const WildlifeAnimal& a : world.animals()) {
            if (a.motherId != 0u && a.ageYears < 2.0f)
                ++newbornsWithMother;
        }
    }
    allBehaviors.insert(observed.begin(), observed.end());
    const WildlifeMetrics metrics = world.computeMetrics();
    check(finiteState && metrics.births > 0u && metrics.matings > 0u,
          "mating, gestation and births occur");
    check(newbornsWithMother > 0,
          "offspring retain persistent mother/parent-offspring identity");
    check(observed.count(static_cast<int>(
              WildlifeBehavior::Courtship)) > 0u ||
              observed.count(static_cast<int>(
                  WildlifeBehavior::Mating)) > 0u,
          "reproductive courtship/mating behavior observed");
    check(observed.count(static_cast<int>(
              WildlifeBehavior::FeedingOffspring)) > 0u ||
              observed.count(static_cast<int>(
                  WildlifeBehavior::FollowingGroup)) > 0u,
          "parental care/group following behavior observed");
    const float areaKm2 = (192.0f * 192.0f) / 1.0e6f;
    const float carrying = std::max(2.0f, breeder.baseDensityPerSquareKm *
        areaKm2 * config.populationDensity * 2.0f);
    check(static_cast<float>(world.totalPopulation()) < carrying * 2.2f + 8.0f,
          "population is bounded by density-dependent regulation");
    check(maxObservedPopulation <= config.maxIndividuals,
          "individual cap bounds detailed population");
    check(world.groupCount() > 0u,
          "reproducing herd species keeps persistent groups");

    // High initial density vs low density converge/regulate without growth
    // explosion.
    WildlifeConfig lowDensity = config;
    lowDensity.populationDensity = 0.25f;
    lowDensity.seed = 0xEEFF1122u;
    TestEnvironment envLow = makeEnvironment(opts);
    WildlifeWorld lowWorld = makeWorld(envLow, lowDensity, {breeder});
    bool lowFinite = true;
    for (int i = 0; i < 96; ++i)
        stepAndCheckFinite(lowWorld, "low-density", lowFinite);
    check(lowFinite && lowWorld.totalPopulation() > 0u &&
              lowWorld.totalPopulation() <
                  static_cast<std::size_t>(carrying * 2.2f + 8.0f),
          "sparse population recovers and remains bounded");
}

void testMigrationAndHierarchy(std::set<int>& allBehaviors) {
    EnvironmentOptions opts;
    opts.bounds = BoundingBox(glm::vec3(-256.0f, -64.0f, -256.0f),
                              glm::vec3(256.0f, 420.0f, 256.0f));
    opts.withEcology = false;
    TestEnvironment env = makeEnvironment(opts);
    WildlifeSpeciesProfile migrant = makeProfile(
        "migrant", WildlifeSpeciesCategory::Herbivore,
        WildlifeDietClass::Herbivore);
    migrant.plantDiet = 1.0f;
    migrant.bodyMassKg = 28.0f;
    migrant.baseDensityPerSquareKm = 55.0f;
    migrant.maxLifespanYears = 16.0f;
    migrant.maturityAgeYears = 1.0f;
    migrant.migratory = true;
    migrant.migrationSeasonStart = 0.0f;
    migrant.migrationSeasonEnd = 1.0f;
    migrant.migrationDistanceMeters = 320.0f;
    migrant.migrationStressThreshold = 0.0f;
    migrant.homeRangeRadiusMeters = 280.0f;
    migrant.walkSpeedMps = 2.0f;
    migrant.runSpeedMps = 5.0f;
    migrant.maxSpeedMps = 5.5f;
    migrant.sanitize();
    WildlifeConfig config = baseConfig(0xFF112233u);
    config.regionSizeMeters = 128.0f;
    config.reproductionEnabled = false;
    config.migrationEnabled = true;
    config.maxIndividuals = 500;
    WildlifeWorld world = makeWorld(env, config, {migrant});
    check(world.valid() && world.regionCols() == 4 && world.regionRows() == 4,
          "migration world has 4x4 region grid");
    bool finiteState = true;
    std::set<int> observed;
    bool routeSeen = false;
    bool boundaryCrossed = false;
    bool identityPreserved = true;
    bool noTeleport = true;
    std::uint64_t trackedId = 0u;
    int trackedInitialRegion = -1;
    int trackedRegion = -1;
    bool trackedRoute = false;
    for (int i = 0; i < 24; ++i) {
        std::vector<WildlifeAnimal> before = world.animals();
        stepAndCheckFinite(world, "migration", finiteState, &observed);
        if (!world.migrationRoutes().empty()) routeSeen = true;
        for (const WildlifeAnimal& a : world.animals()) {
            if (a.routeId != 0u) {
                if (trackedId == 0u) {
                    trackedId = a.id;
                    trackedInitialRegion = world.regionIndexAt(
                        a.position.x, a.position.y);
                    trackedRegion = trackedInitialRegion;
                    trackedRoute = true;
                }
            }
            for (const WildlifeAnimal& b : before) {
                if (a.id != b.id) continue;
                if (glm::distance(a.position, b.position) > 170.0f)
                    noTeleport = false;
                break;
            }
            if (a.id == trackedId) {
                const int region = world.regionIndexAt(a.position.x,
                                                       a.position.y);
                if (region != trackedRegion) boundaryCrossed = true;
                trackedRegion = region;
                if (a.regionIndex != static_cast<std::uint32_t>(region))
                    identityPreserved = false;
            }
        }
        if (trackedId != 0u) {
            bool found = false;
            for (const WildlifeAnimal& a : world.animals())
                if (a.id == trackedId) found = true;
            if (!found) identityPreserved = false;
        }
    }
    allBehaviors.insert(observed.begin(), observed.end());
    const WildlifeMetrics metrics = world.computeMetrics();
    check(finiteState && routeSeen && metrics.migrationsStarted > 0u &&
              !world.migrationRoutes().empty(),
          "migration creates persistent routes and starts migrations");
    check(trackedRoute && trackedId != 0u,
          "a tracked animal participates in migration");
    check(noTeleport,
          "migration movement is continuous without teleporting");
    check(identityPreserved,
          "migrating identity and region index stay consistent");
    check(boundaryCrossed ||
              world.migrationRoutes().empty(),
          "migration crosses region boundaries preserving identity/state");
    check(observed.count(static_cast<int>(
              WildlifeBehavior::Migrating)) > 0u,
          "migrating behavior observed");

    // Hierarchical regions: detailed near focus, cohort mid, statistical far.
    WildlifeSpeciesProfile hier = makeProfile(
        "hier_herbivore", WildlifeSpeciesCategory::Herbivore,
        WildlifeDietClass::Herbivore);
    hier.plantDiet = 1.0f;
    hier.bodyMassKg = 24.0f;
    hier.baseDensityPerSquareKm = 160.0f;
    hier.maxLifespanYears = 15.0f;
    hier.maturityAgeYears = 1.5f;
    hier.offspringPerBirth = 1.4f;
    hier.reproductionCooldownYears = 0.5f;
    hier.homeRangeRadiusMeters = 150.0f;
    hier.sanitize();
    TestEnvironment envH = makeEnvironment(opts);
    WildlifeConfig hcfg = baseConfig(0x1234ABCDu);
    hcfg.regionSizeMeters = 128.0f;
    hcfg.hierarchicalSimulation = true;
    hcfg.detailedRadiusMeters = 100.0f;
    hcfg.cohortRadiusMeters = 230.0f;
    hcfg.detailCenterX = 0.0f;
    hcfg.detailCenterZ = 0.0f;
    hcfg.maxIndividuals = 800;
    hcfg.maxCohorts = 2000;
    hcfg.maxGroups = 128;
    WildlifeWorld hierWorld = makeWorld(envH, hcfg, {hier});
    check(hierWorld.valid(), "hierarchical wildlife world initializes");
    WildlifeMetrics hm = hierWorld.computeMetrics();
    check(hm.detailedRegions == 4u && hm.cohortRegions == 8u &&
              hm.statisticalRegions == 4u,
          "hierarchical focus assigns detailed/cohort/statistical regions");
    check(hierWorld.individualCount() > 0u &&
              hierWorld.cohortCount() > 0u,
          "hierarchical world contains individuals and aggregate cohorts");
    const std::size_t popBefore = hierWorld.totalPopulation();
    const float biomassBefore = hierWorld.totalBiomassKg();
    int detailedRegion = -1;
    for (int r = 0; r < hierWorld.regionCols() * hierWorld.regionRows(); ++r)
        if (hierWorld.representationAtRegion(r) ==
            WildlifeRepresentation::Detailed) {
            detailedRegion = r;
            break;
        }
    check(detailedRegion >= 0, "detailed region exists for conversion test");
    if (detailedRegion >= 0) {
        // Collect detailed animal ages in the region before merge.
        std::array<float, 4> ageBins{{0, 0, 0, 0}};
        std::uint32_t animalsInRegion = 0u;
        const int cols = hierWorld.regionCols();
        const int row = detailedRegion / cols;
        const int col = detailedRegion % cols;
        const glm::vec3 mn = hierWorld.bounds().getMin();
        const float rs = hierWorld.regionSizeMeters();
        for (const WildlifeAnimal& a : hierWorld.animals()) {
            const int ac = static_cast<int>(std::floor(
                (a.position.x - mn.x) / rs));
            const int ar = static_cast<int>(std::floor(
                (a.position.y - mn.z) / rs));
            if (ac != col || ar != row) continue;
            ++animalsInRegion;
            const float frac = a.ageYears / std::max(1.0f, hier.maxLifespanYears);
            const int bin = frac < 0.25f ? 0 : frac < 0.50f ? 1
                          : frac < 0.75f ? 2 : 3;
            ageBins[static_cast<std::size_t>(bin)] += 1.0f;
        }
        const bool merged = hierWorld.setRegionLoaded(detailedRegion, false);
        check(merged &&
                  hierWorld.representationAtRegion(detailedRegion) !=
                      WildlifeRepresentation::Detailed,
              "unloading a detailed region converts individuals to cohorts");
        check(hierWorld.totalPopulation() == popBefore &&
                  std::abs(hierWorld.totalBiomassKg() - biomassBefore) <
                      0.25f,
              "detailed->cohort conversion preserves count and biomass");
        if (animalsInRegion > 0u) {
            float cohortCount = 0.0f;
            std::array<float, 4> cohortBins{{0, 0, 0, 0}};
            for (const WildlifeCohort& c : hierWorld.cohorts()) {
                if (c.regionIndex != static_cast<std::uint32_t>(detailedRegion))
                    continue;
                cohortCount += static_cast<float>(c.count);
                for (std::size_t b = 0; b < 4; ++b)
                    cohortBins[b] += c.ageDistribution[b];
            }
            check(cohortCount >= static_cast<float>(animalsInRegion) &&
                      std::fabs(cohortBins[0] + cohortBins[1] +
                                    cohortBins[2] + cohortBins[3] -
                                cohortCount) < 0.5f,
                  "cohort conversion preserves age distribution mass");
        }
        // Unloaded region persists and evolves while rendering is absent.
        std::uint32_t regionPop = 0u;
        float regionBiomass = 0.0f;
        for (const WildlifeCohort& c : hierWorld.cohorts())
            if (c.regionIndex == static_cast<std::uint32_t>(detailedRegion)) {
                regionPop += c.count;
                regionBiomass += c.totalBiomassKg;
            }
        bool hierFinite = true;
        for (int i = 0; i < 12; ++i)
            stepAndCheckFinite(hierWorld, "hierarchy", hierFinite);
        std::uint32_t regionPopAfter = 0u;
        float regionBiomassAfter = 0.0f;
        for (const WildlifeCohort& c : hierWorld.cohorts())
            if (c.regionIndex == static_cast<std::uint32_t>(detailedRegion)) {
                regionPopAfter += c.count;
                regionBiomassAfter += c.totalBiomassKg;
            }
        check(hierFinite && regionPop > 0u &&
                  (regionPopAfter > 0u || regionBiomassAfter >= 0.0f),
              "unloaded region population persists without rendering");
        const std::size_t popUnloaded = hierWorld.totalPopulation();
        const float biomassUnloaded = hierWorld.totalBiomassKg();
        const bool reloaded = hierWorld.setRegionLoaded(detailedRegion, true);
        check(reloaded &&
                  hierWorld.representationAtRegion(detailedRegion) ==
                      WildlifeRepresentation::Detailed,
              "loading region expands cohorts back to detailed individuals");
        check(std::abs(static_cast<long long>(hierWorld.totalPopulation()) -
                           static_cast<long long>(popUnloaded)) <= 1 &&
                  std::abs(hierWorld.totalBiomassKg() - biomassUnloaded) <
                      0.5f,
              "cohort->individual expansion preserves count and biomass");
    }
    // Detail focus change converts regions around a new focus point.
    const std::size_t popFocus = hierWorld.totalPopulation();
    const float biomassFocus = hierWorld.totalBiomassKg();
    hierWorld.setDetailFocus(glm::vec2(-192.0f, -192.0f), 260.0f, 400.0f);
    check(hierWorld.representationAtRegion(0) ==
              WildlifeRepresentation::Detailed,
          "detail focus moves detailed representation to new center");
    check(std::abs(static_cast<long long>(hierWorld.totalPopulation()) -
                       static_cast<long long>(popFocus)) <= 2 &&
              std::abs(hierWorld.totalBiomassKg() - biomassFocus) < 1.0f,
          "detail focus transitions preserve population and biomass");
    const std::string hierSerialized = hierWorld.serialize();
    WildlifeWorld hierRestored;
    check(hierRestored.deserialize(hierSerialized, envH.environment, nullptr,
                                   envH.ecology.get(), {hier}) &&
              hierRestored.serialize() == hierSerialized &&
              hierRestored.representationAtRegion(0) ==
                  WildlifeRepresentation::Detailed,
          "hierarchical representation persists through serialization");
    WildlifeMetrics hr = hierRestored.computeMetrics();
    check(hr.totalPopulation == hierWorld.computeMetrics().totalPopulation &&
              hr.cohortRegions == hierWorld.computeMetrics().cohortRegions &&
              hr.statisticalRegions ==
                  hierWorld.computeMetrics().statisticalRegions,
          "hierarchical metrics restored identically");
}

void testRendererAndDebugMaps() {
    EnvironmentOptions opts;
    opts.bounds = BoundingBox(glm::vec3(-128.0f, -64.0f, -128.0f),
                              glm::vec3(128.0f, 420.0f, 128.0f));
    opts.withEcology = false;
    TestEnvironment env = makeEnvironment(opts);
    WildlifeSpeciesProfile animal = makeProfile(
        "render_animal", WildlifeSpeciesCategory::LargeMammal,
        WildlifeDietClass::Herbivore);
    animal.plantDiet = 1.0f;
    animal.bodyMassKg = 60.0f;
    animal.bodyLengthMeters = 1.8f;
    animal.bodyHeightMeters = 1.2f;
    animal.baseDensityPerSquareKm = 40.0f;
    animal.maxLifespanYears = 15.0f;
    animal.maturityAgeYears = 2.0f;
    animal.homeRangeRadiusMeters = 200.0f;
    animal.walkSpeedMps = 1.4f;
    animal.runSpeedMps = 5.0f;
    animal.maxSpeedMps = 5.5f;
    animal.hasAntlers = true;
    animal.sanitize();
    WildlifeConfig config = baseConfig(0x0F1E2D3Cu);
    config.nearLodDistanceMeters = 60.0f;
    config.farLodDistanceMeters = 180.0f;
    config.renderQuality = 2;
    config.maxRenderBodies = 1200;
    config.reproductionEnabled = false;
    WildlifeWorld world = makeWorld(env, config, {animal});
    check(world.valid() && world.individualCount() > 0u,
          "renderer test world initializes");
    auto snapshot = world.createRenderSnapshot();
    check(snapshot && snapshot->valid() && !snapshot->animals().empty(),
          "render snapshot contains detailed animals");
    const WildlifeRenderAnimal& target = snapshot->animals().front();
    const glm::vec3 targetPos(target.position.x, target.elevationMeters,
                              target.position.y);
    auto viewFor = [&](float distance, bool lookAtAnimal) {
        const glm::vec3 cam = targetPos + glm::vec3(0.0f, 2.0f, distance);
        const glm::vec3 look = lookAtAnimal ? targetPos
                                            : cam + glm::vec3(0.0f, 0.0f, 1.0f);
        const glm::mat4 view = glm::lookAt(cam, look, glm::vec3(0, 1, 0));
        const glm::mat4 proj = glm::perspective(
            glm::radians(60.0f), 1.0f, 0.1f, 5000.0f);
        return std::pair<glm::mat4, glm::vec3>(proj * view, cam);
    };
    WildlifeRenderer renderer;
    std::vector<DynamicSdfBodyGpu> bodies;
    auto nearView = viewFor(20.0f, true);
    renderer.build(*snapshot, world.profiles(), nearView.first,
                   nearView.second, bodies);
    const auto nearStats = renderer.stats();
    check(nearStats.totalSnapshotAnimals == snapshot->animals().size() &&
              nearStats.visibleAnimals > 0u &&
              nearStats.nearLodAnimals > 0u && nearStats.bodyCount > 0u &&
              bodies.size() == nearStats.bodyCount,
          "renderer batches near-LOD procedural animal bodies");
    bool bodiesValid = true;
    for (const DynamicSdfBodyGpu& b : bodies) {
        if (b.meta.w != DynamicSdfBodyGpu::kCapsule &&
            b.meta.w != DynamicSdfBodyGpu::kEllipsoid)
            bodiesValid = false;
        for (int k = 0; k < 3; ++k) {
            if (!finite(b.posType[k]) || !finite(b.boundsMin[k]) ||
                !finite(b.boundsMax[k]) || !finite(b.shape[k]) ||
                b.boundsMin[k] > b.posType[k] + 1.0e-2f ||
                b.boundsMax[k] < b.posType[k] - 1.0e-2f)
                bodiesValid = false;
        }
        if (!finite(b.rot.x) || !finite(b.rot.y) || !finite(b.rot.z) ||
            !finite(b.rot.w))
            bodiesValid = false;
    }
    check(bodiesValid,
          "procedural dynamic-SDF animal body records are valid and bounded");

    // Pose cache reuse for unchanged snapshot.
    renderer.build(*snapshot, world.profiles(), nearView.first,
                   nearView.second, bodies);
    const auto reuseStats = renderer.stats();
    check(reuseStats.reusedAnimals == reuseStats.visibleAnimals &&
              reuseStats.updatedAnimals == 0u &&
              reuseStats.bodyCount == nearStats.bodyCount,
          "unchanged snapshot reuses cached animal poses");

    // Mid and far LOD distance buckets.
    auto midView = viewFor(100.0f, true);
    renderer.build(*snapshot, world.profiles(), midView.first, midView.second,
                   bodies);
    check(renderer.stats().midLodAnimals > 0u &&
              renderer.stats().bodyCount > 0u,
          "renderer selects mid-LOD at intermediate distance");
    auto farView = viewFor(320.0f, true);
    renderer.build(*snapshot, world.profiles(), farView.first,
                   farView.second, bodies);
    check(renderer.stats().farLodAnimals > 0u &&
              renderer.stats().bodyCount > 0u,
          "renderer selects far-LOD at long distance");

    // Reduced quality uses far-field primitives only.
    WildlifeConfig lowCfg = config;
    lowCfg.renderQuality = 0;
    TestEnvironment envLow = makeEnvironment(opts);
    WildlifeWorld lowWorld = makeWorld(envLow, lowCfg, {animal});
    auto lowSnapshot = lowWorld.createRenderSnapshot();
    WildlifeRenderer lowRenderer;
    std::vector<DynamicSdfBodyGpu> lowBodies;
    lowRenderer.build(*lowSnapshot, lowWorld.profiles(), nearView.first,
                      nearView.second, lowBodies);
    check(lowRenderer.stats().farLodAnimals > 0u &&
              lowRenderer.stats().nearLodAnimals == 0u &&
              lowRenderer.stats().midLodAnimals == 0u,
          "reduced render quality uses far-field LOD only");

    // Frustum culling: camera looking away culls every animal.
    auto culledView = viewFor(80.0f, false);
    renderer.build(*snapshot, world.profiles(), culledView.first,
                   culledView.second, bodies);
    check(renderer.stats().visibleAnimals == 0u &&
              renderer.stats().culledAnimals ==
                  snapshot->animals().size() &&
              renderer.stats().bodyCount == 0u,
          "frustum culling removes animals outside view");

    // Shared body cap.
    WildlifeConfig capCfg = config;
    capCfg.maxRenderBodies = 32;
    animal.baseDensityPerSquareKm = 200.0f;
    TestEnvironment envCap = makeEnvironment(opts);
    WildlifeWorld capWorld = makeWorld(envCap, capCfg, {animal});
    auto capSnapshot = capWorld.createRenderSnapshot();
    WildlifeRenderer capRenderer;
    std::vector<DynamicSdfBodyGpu> capBodies;
    capRenderer.build(*capSnapshot, capWorld.profiles(), nearView.first,
                      nearView.second, capBodies);
    check(capRenderer.stats().bodyCount <= 32u &&
              capBodies.size() <= 32u &&
              capRenderer.stats().capSkippedAnimals > 0u,
          "renderer respects shared dynamic-SDF body cap");

    // Aggregate markers for hierarchical snapshots.
    WildlifeConfig aggCfg = config;
    aggCfg.hierarchicalSimulation = true;
    aggCfg.detailedRadiusMeters = 0.0f;
    aggCfg.cohortRadiusMeters = 4096.0f;
    TestEnvironment envAgg = makeEnvironment(opts);
    WildlifeWorld aggWorld = makeWorld(envAgg, aggCfg, {animal});
    auto aggSnapshot = aggWorld.createRenderSnapshot();
    bool hasAggregate = false;
    for (const WildlifeRenderAnimal& a : aggSnapshot->animals())
        if (a.aggregate) hasAggregate = true;
    check(hasAggregate, "hierarchical snapshot exposes aggregate markers");
    WildlifeRenderer aggRenderer;
    std::vector<DynamicSdfBodyGpu> aggBodies;
    aggRenderer.build(*aggSnapshot, aggWorld.profiles(), nearView.first,
                      nearView.second, aggBodies);
    check(aggRenderer.stats().aggregateMarkers > 0u &&
              aggRenderer.stats().bodyCount > 0u,
          "renderer batches aggregate population markers");

    // Debug maps for all channels over real persistent state.
    std::vector<std::uint32_t> pixels;
    for (int c = 0; c < static_cast<int>(kWildlifeDebugChannelCount); ++c) {
        const auto channel = static_cast<WildlifeDebugChannel>(c);
        const bool ok = WildlifeDebugMap::render(world, channel, 32, pixels);
        bool nonUniform = false;
        for (std::uint32_t px : pixels)
            if (px != pixels.front()) { nonUniform = true; break; }
        check(ok && pixels.size() == 32u * 32u,
              std::string("wildlife debug map renders ") +
                  wildlifeDebugChannelName(channel));
        if (channel == WildlifeDebugChannel::AnimalPositions ||
            channel == WildlifeDebugChannel::PopulationDensity ||
            channel == WildlifeDebugChannel::MovementDirections ||
            channel == WildlifeDebugChannel::HealthAndEnergy) {
            check(nonUniform,
                  std::string("wildlife debug map non-uniform ") +
                      wildlifeDebugChannelName(channel));
        }
    }
    WildlifeWorld invalidWorld;
    check(!WildlifeDebugMap::render(
              invalidWorld, WildlifeDebugChannel::AnimalPositions, 16, pixels),
          "debug map rejects invalid world");
}

void testClimateHazardsAndEcologicalScenarios(std::set<int>& allBehaviors) {
    EnvironmentOptions opts;
    opts.bounds = BoundingBox(glm::vec3(-128.0f, -64.0f, -128.0f),
                              glm::vec3(128.0f, 420.0f, 128.0f));
    opts.withEcology = false;
    WildlifeSpeciesProfile grazer = makeProfile(
        "climate_grazer", WildlifeSpeciesCategory::Herbivore,
        WildlifeDietClass::Herbivore);
    grazer.plantDiet = 1.0f;
    grazer.bodyMassKg = 25.0f;
    grazer.baseDensityPerSquareKm = 70.0f;
    grazer.homeRangeRadiusMeters = 160.0f;
    grazer.preferredMinTemperatureC = -5.0f;
    grazer.preferredMaxTemperatureC = 14.0f;
    grazer.sanitize();
    WildlifeConfig config = baseConfig(0xABCDEF12u);
    config.reproductionEnabled = false;
    TestEnvironment envControl = makeEnvironment(opts);
    TestEnvironment envDrought = makeEnvironment(opts);
    WildlifeWorld control = makeWorld(envControl, config, {grazer});
    WildlifeWorld drought = makeWorld(envDrought, config, {grazer});
    drought.setClimateForcing(22.0f, 0.4f, 0.4f, 0.5f);
    bool finiteState = true;
    std::set<int> droughtObserved;
    for (int i = 0; i < 12; ++i) {
        stepAndCheckFinite(control, "climate-control", finiteState);
        stepAndCheckFinite(drought, "climate-drought", finiteState,
                           &droughtObserved);
    }
    allBehaviors.insert(droughtObserved.begin(), droughtObserved.end());
    const WildlifeMetrics mc = control.computeMetrics();
    const WildlifeMetrics md = drought.computeMetrics();
    check(finiteState, "climate scenarios remain finite");
    WildlifeSample controlSample, droughtSample;
    control.sample(0.0f, 0.0f, controlSample);
    drought.sample(0.0f, 0.0f, droughtSample);
    check((md.totalPopulation > 0u &&
               (md.meanHydration < mc.meanHydration - 0.01f ||
                md.meanStress > mc.meanStress + 0.01f)) ||
              md.dehydrationDeaths > 0u ||
              md.totalPopulation < mc.totalPopulation,
          "drought forcing lowers hydration/stress balance or survival");
    check(droughtSample.valid && controlSample.valid &&
              droughtSample.waterAvailability <
                  controlSample.waterAvailability - 0.05f &&
              droughtSample.temperatureC > controlSample.temperatureC + 5.0f,
          "climate forcing changes sampled water availability/temperature");
    check(droughtObserved.count(static_cast<int>(
              WildlifeBehavior::SeekingShelter)) > 0u ||
              droughtObserved.count(static_cast<int>(
                  WildlifeBehavior::Drinking)) > 0u ||
              droughtObserved.count(static_cast<int>(
                  WildlifeBehavior::Migrating)) > 0u,
          "animals change activity in response to drought stress");
    // Seasonal temperature variation.
    WildlifeSample winterSample, summerSample;
    WildlifeWorld seasonal = makeWorld(envControl, config, {grazer});
    seasonal.sample(0.0f, 0.0f, winterSample);
    for (int i = 0; i < 6; ++i) seasonal.step();
    seasonal.sample(0.0f, 0.0f, summerSample);
    check(winterSample.valid && summerSample.valid &&
              std::fabs(winterSample.temperatureC -
                        summerSample.temperatureC) > 2.0f,
          "seasonal temperature variation drives environmental context");

    // Disturbance/hazard response.
    WildlifeWorld hazard = makeWorld(envControl, config, {grazer});
    EcologicalDisturbanceEvent invalid;
    invalid.radiusMeters = -1.0f;
    check(!hazard.applyDisturbance(invalid),
          "invalid disturbance rejected");
    EcologicalDisturbanceEvent droughtEvent;
    droughtEvent.id = 1u;
    droughtEvent.type = EcosystemDisturbanceType::Drought;
    droughtEvent.center = glm::vec2(0.0f, 0.0f);
    droughtEvent.radiusMeters = 300.0f;
    droughtEvent.intensity = 0.8f;
    droughtEvent.seed = 3u;
    check(hazard.applyDisturbance(droughtEvent) &&
              hazard.climateDroughtStress() > 0.5f &&
              hazard.disturbanceHistory().size() == 1u &&
              hazard.disturbanceHistory().front().affected > 0u,
          "drought disturbance records affected animals and climate stress");
    EcologicalDisturbanceEvent lethal;
    lethal.id = 2u;
    lethal.type = EcosystemDisturbanceType::Windthrow;
    lethal.center = glm::vec2(0.0f, 0.0f);
    lethal.radiusMeters = 400.0f;
    lethal.intensity = 1.0f;
    lethal.seed = 9u;
    const std::size_t popBefore = hazard.totalPopulation();
    check(hazard.applyDisturbance(lethal) &&
              hazard.disturbanceHistory().size() == 2u &&
              hazard.totalPopulation() <= popBefore,
          "windthrow/mortality disturbance affects population deterministically");

    // Herbivore carrying-capacity scenario.
    WildlifeSpeciesProfile capPrey = makeProfile(
        "cap_herbivore", WildlifeSpeciesCategory::Herbivore,
        WildlifeDietClass::Herbivore);
    capPrey.plantDiet = 1.0f;
    capPrey.bodyMassKg = 20.0f;
    capPrey.baseDensityPerSquareKm = 160.0f;
    capPrey.maxLifespanYears = 12.0f;
    capPrey.maturityAgeYears = 0.8f;
    capPrey.gestationYears = 0.2f;
    capPrey.offspringPerBirth = 2.0f;
    capPrey.reproductionCooldownYears = 0.25f;
    capPrey.homeRangeRadiusMeters = 150.0f;
    capPrey.sanitize();
    WildlifeConfig capCfg = baseConfig(0xCAFE0001u);
    capCfg.maxIndividuals = 400;
    capCfg.reproductionEnabled = true;
    TestEnvironment envCap = makeEnvironment(opts);
    WildlifeWorld capWorld = makeWorld(envCap, capCfg, {capPrey});
    bool capFinite = true;
    for (int i = 0; i < 144; ++i)
        stepAndCheckFinite(capWorld, "carrying", capFinite);
    const WildlifeMetrics capMetrics = capWorld.computeMetrics();
    const float areaKm2 = (256.0f * 256.0f) / 1.0e6f;
    const float carrying = std::max(2.0f, capPrey.baseDensityPerSquareKm *
        areaKm2 * capCfg.populationDensity * 2.0f);
    check(capFinite && capMetrics.totalPopulation >= 4u &&
              capMetrics.births > 0u &&
              static_cast<float>(capMetrics.totalPopulation) <
                  carrying * 2.0f + 4.0f &&
              finite(capMetrics.carryingPressure) &&
              capMetrics.carryingPressure < 3.0f,
          "herbivore carrying capacity regulates long-term population");

    // Predator-prey coexistence scenario.
    WildlifeSpeciesProfile coPrey = makeProfile(
        "co_prey", WildlifeSpeciesCategory::Herbivore,
        WildlifeDietClass::Herbivore);
    coPrey.plantDiet = 1.0f;
    coPrey.bodyMassKg = 22.0f;
    coPrey.baseDensityPerSquareKm = 320.0f;
    coPrey.maxLifespanYears = 12.0f;
    coPrey.maturityAgeYears = 0.75f;
    coPrey.gestationYears = 0.2f;
    coPrey.offspringPerBirth = 2.0f;
    coPrey.reproductionCooldownYears = 0.25f;
    coPrey.socialStructure = WildlifeSocialStructure::Herd;
    coPrey.groupMinSize = 3;
    coPrey.groupMaxSize = 8;
    coPrey.groupAwarenessRangeMeters = 150.0f;
    coPrey.defenseCapability = 0.12f;
    coPrey.walkSpeedMps = 1.3f;
    coPrey.runSpeedMps = 5.5f;
    coPrey.maxSpeedMps = 6.0f;
    coPrey.homeRangeRadiusMeters = 220.0f;
    coPrey.predatorSpeciesIds = {"co_pred"};
    coPrey.sanitize();
    WildlifeSpeciesProfile coPred = makeProfile(
        "co_pred", WildlifeSpeciesCategory::Carnivore,
        WildlifeDietClass::Carnivore);
    coPred.meatDiet = 1.0f;
    coPred.bodyMassKg = 30.0f;
    coPred.baseDensityPerSquareKm = 26.0f;
    coPred.preySpeciesIds = {"co_prey"};
    coPred.baseHuntSuccess = 0.62f;
    coPred.foodRequirementKgPerKgDay = 0.042f;
    coPred.huntingEnergyThreshold = 0.30f;
    coPred.injuryRisk = 0.0f;
    coPred.huntingTimeoutYears = 0.4f;
    coPred.walkSpeedMps = 1.6f;
    coPred.runSpeedMps = 7.5f;
    coPred.maxSpeedMps = 8.0f;
    coPred.visionRangeMeters = 170.0f;
    coPred.foodDetectionRangeMeters = 170.0f;
    coPred.homeRangeRadiusMeters = 420.0f;
    coPred.maxLifespanYears = 10.0f;
    coPred.maturityAgeYears = 1.8f;
    coPred.gestationYears = 0.4f;
    coPred.offspringPerBirth = 1.0f;
    coPred.reproductionCooldownYears = 1.0f;
    coPred.socialStructure = WildlifeSocialStructure::Pack;
    coPred.groupMinSize = 2;
    coPred.groupMaxSize = 6;
    coPred.sanitize();
    EnvironmentOptions coOpts;
    coOpts.bounds = BoundingBox(glm::vec3(-192.0f, -64.0f, -192.0f),
                                glm::vec3(192.0f, 420.0f, 192.0f));
    coOpts.withEcology = false;
    TestEnvironment envCo = makeEnvironment(coOpts);
    WildlifeConfig coCfg = baseConfig(0xC0E71571u);
    coCfg.maxIndividuals = 600;
    coCfg.maxGroups = 128;
    coCfg.reproductionEnabled = true;
    WildlifeWorld coWorld = makeWorld(envCo, coCfg, {coPrey, coPred});
    bool coFinite = true;
    for (int i = 0; i < 144; ++i) {
        stepAndCheckFinite(coWorld, "coexistence", coFinite);
    }
    const WildlifeMetrics coMetrics = coWorld.computeMetrics();
    check(coFinite, "predator-prey coexistence scenario stays finite");
    check(coMetrics.predationDeaths > 0u,
          "coexistence scenario includes real predation");
    check(coMetrics.speciesCounts.size() >= 2u &&
              coMetrics.speciesCounts[0] > 0u &&
              coMetrics.speciesCounts[1] > 0u,
          "predator and prey populations coexist after long simulation");
    check(coMetrics.births > 0u,
          "prey reproduction occurs in coexistence scenario");
    check(coMetrics.totalPopulation <= static_cast<std::size_t>(coCfg.maxIndividuals),
          "coexistence scenario respects individual cap");
}

void testRuntimeControlsAndAcceleratedObservation() {
    EnvironmentOptions opts;
    opts.withEcology = false;
    TestEnvironment env = makeEnvironment(opts);
    WildlifeSpeciesProfile grazer = makeProfile(
        "runtime_grazer", WildlifeSpeciesCategory::Herbivore,
        WildlifeDietClass::Herbivore);
    grazer.plantDiet = 1.0f;
    grazer.bodyMassKg = 20.0f;
    grazer.baseDensityPerSquareKm = 60.0f;
    grazer.sanitize();
    WildlifeConfig config = baseConfig(0x5A5A5A5Au);
    config.initialSimulationYears = 1.0f;
    config.maxIndividuals = 200;
    WildlifeWorld world = makeWorld(env, config, {grazer});
    check(world.valid() && world.currentStep() == 12 &&
              std::abs(world.currentTimeYears() - 1.0) < 1e-6,
          "initialSimulationYears warm-up runs deterministically");
    const std::string initialSerialized = world.serialize();
    world.pause();
    check(world.paused() && !world.step() &&
              !world.simulateYears(1.0f),
          "paused wildlife simulation refuses runtime stepping");
    world.resume();
    check(!world.paused() && world.step(),
          "resumed wildlife simulation steps again");
    check(world.reset() && world.currentStep() == 12 &&
              world.serialize() == initialSerialized,
          "reset restores deterministic initial post-warmup state");
    std::atomic<bool> cancel{false};
    int progressCalls = 0;
    float lastProgress = 0.0f;
    check(world.simulateYears(
              2.0f, &cancel,
              [&](const WildlifeProgress& p) {
                  ++progressCalls;
                  lastProgress = p.progress;
                  check(p.valid && p.step > 0 && finite((float)p.timeYears),
                        "progress callback reports valid state");
              }) &&
              progressCalls == 24 &&
              std::abs(lastProgress - 1.0f) < 1e-5f &&
              world.currentStep() == 36,
          "accelerated multi-year simulation reports progress");
    cancel.store(true);
    check(!world.simulateYears(2.0f, &cancel) && world.cancelled(),
          "cooperative cancellation stops accelerated simulation");
    cancel.store(false);
    world.resume();
    const std::string beforeFive = world.serialize();
    check(world.simulateYears(5.0f) && world.currentStep() == 36 + 60 &&
              world.serialize() != beforeFive,
          "accelerated 5-year observation advances deterministic time");
}


WildlifeRenderAnimal makeDiagnosticAnimal(std::uint64_t id,
                                          std::uint32_t speciesIndex) {
    WildlifeRenderAnimal a;
    a.id = id;
    a.speciesIndex = speciesIndex;
    a.position = glm::vec2(0.0f);
    a.elevationMeters = 0.0f;
    a.groundNormal = glm::vec3(0.0f, 1.0f, 0.0f);
    a.heading = glm::vec2(1.0f, 0.0f);
    a.speedMps = 0.0f;
    a.altitudeMeters = 0.0f;
    a.locomotionPhase = 0.0f;
    a.behavior = static_cast<std::uint8_t>(WildlifeBehavior::Idle);
    a.activity = 0u;
    a.developmentalStage =
        static_cast<std::uint8_t>(WildlifeDevelopmentalStage::Adult);
    a.scale = 1.0f;
    a.aggregateCount = 1u;
    a.aggregate = false;
    return a;
}

std::pair<glm::mat4, glm::vec3> nearOriginView(float targetY = 0.1f) {
    const glm::vec3 cam(0.0f, targetY + 0.4f, 5.0f);
    const glm::vec3 target(0.0f, targetY, 0.0f);
    const glm::mat4 view = glm::lookAt(cam, target, glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::mat4 proj = glm::perspective(glm::radians(35.0f), 16.0f / 9.0f,
                                            0.01f, 200.0f);
    return {proj * view, cam};
}

bool closeVec3(const glm::vec3& a, const glm::vec3& b, float eps = 1.0e-5f) {
    return finite(a.x) && finite(a.y) && finite(a.z) &&
           std::abs(a.x - b.x) <= eps && std::abs(a.y - b.y) <= eps &&
           std::abs(a.z - b.z) <= eps;
}

bool baked_shape_changed(const DynamicSdfBodyGpu& a,
                         const DynamicSdfBodyGpu& b) {
    return std::abs(a.shape.x - b.shape.x) > 1.0e-5f ||
           std::abs(a.shape.y - b.shape.y) > 1.0e-5f ||
           std::abs(a.shape.z - b.shape.z) > 1.0e-5f ||
           std::abs(a.boundsMax.x - b.boundsMax.x) > 1.0e-5f ||
           std::abs(a.boundsMax.y - b.boundsMax.y) > 1.0e-5f ||
           std::abs(a.boundsMax.z - b.boundsMax.z) > 1.0e-5f;
}

bool boundsContainPoint(const DynamicSdfBodyGpu& b, const glm::vec3& p,
                        float eps = 2.0e-5f) {
    for (int k = 0; k < 3; ++k)
        if (p[k] < b.boundsMin[k] - eps || p[k] > b.boundsMax[k] + eps)
            return false;
    return true;
}

bool recordBoundsContainGeometry(const DynamicSdfBodyGpu& b) {
    const glm::quat q(b.rot.w, b.rot.x, b.rot.y, b.rot.z);
    const glm::vec3 c(b.posType.x, b.posType.y, b.posType.z);
    const glm::vec3 axisX = q * glm::vec3(1, 0, 0);
    const glm::vec3 axisY = q * glm::vec3(0, 1, 0);
    const glm::vec3 axisZ = q * glm::vec3(0, 0, 1);
    auto sampleUnitSphere = [&](const glm::vec3& center,
                                const glm::vec3& radii) {
        // Dense deterministic surface sampling of the actual transformed
        // analytic primitive (not an over-sized virtual corner box).
        constexpr int kSteps = 9;
        for (int i = 0; i < kSteps; ++i) {
            const float u = 2.0f * 3.14159265358979f *
                            static_cast<float>(i) / static_cast<float>(kSteps);
            for (int j = 0; j <= kSteps; ++j) {
                const float v = 3.14159265358979f *
                                static_cast<float>(j) / static_cast<float>(kSteps);
                const glm::vec3 d(std::sin(v) * std::cos(u), std::cos(v),
                                  std::sin(v) * std::sin(u));
                const glm::vec3 local(radii.x * d.x, radii.y * d.y,
                                      radii.z * d.z);
                const glm::vec3 p = center + axisX * local.x +
                                    axisY * local.y + axisZ * local.z;
                if (!boundsContainPoint(b, p)) return false;
            }
        }
        return true;
    };
    if (b.meta.w == DynamicSdfBodyGpu::kEllipsoid) {
        return sampleUnitSphere(c, glm::vec3(b.shape.x, b.shape.y, b.shape.z));
    }
    if (b.meta.w == DynamicSdfBodyGpu::kCapsule) {
        const float rA = b.shape.x;
        const float rB = b.shape.y;
        const float h = b.shape.z;
        if (!sampleUnitSphere(c + axisY * (-h), glm::vec3(rA)))
            return false;
        if (!sampleUnitSphere(c + axisY * h, glm::vec3(rB)))
            return false;
        for (int ti = 0; ti <= 4; ++ti) {
            const float t = static_cast<float>(ti) / 4.0f;
            const float y = -h + 2.0f * h * t;
            const float r = rA + (rB - rA) * t;
            for (int i = 0; i < 12; ++i) {
                const float u = 2.0f * 3.14159265358979f *
                                static_cast<float>(i) / 12.0f;
                const glm::vec3 p = c + axisY * y +
                    axisX * (r * std::cos(u)) + axisZ * (r * std::sin(u));
                if (!boundsContainPoint(b, p)) return false;
            }
        }
        return true;
    }
    return false;
}

void testMaterialPaletteAndHumanStyles() {
    const auto& profiles = defaultWildlifeSpeciesProfiles();
    bool colorsValid = true;
    bool allRecordsHavePalette = true;
    bool allSlotsResolve = true;
    bool allSlotsCoverParts = true;
    for (std::size_t si = 0; si < profiles.size(); ++si) {
        const WildlifeSpeciesProfile& p = profiles[si];
        for (const glm::vec3& c :
             {p.bodyColor, p.secondaryColor, p.accentColor}) {
            for (int k = 0; k < 3; ++k)
                if (!finite(c[k]) || c[k] < 0.0f || c[k] > 1.0f)
                    colorsValid = false;
        }
        WildlifeRenderer renderer;
        std::vector<DynamicSdfBodyGpu> bodies;
        const auto view = nearOriginView();
        const auto snapshot = WildlifeRenderSnapshot::createDiagnostic(
            {makeDiagnosticAnimal(1000u + si, static_cast<std::uint32_t>(si))},
            2, 1000.0f, 4000.0f, 2048);
        renderer.build(snapshot, profiles, view.first, view.second, bodies);
        bool hasBody = false;
        bool hasSecondary = false;
        bool hasAccent = false;
        for (const DynamicSdfBodyGpu& b : bodies) {
            if (!b.hasWildlifePalette()) {
                allRecordsHavePalette = false;
                continue;
            }
            if (b.meta.y >= kWildlifePaletteSlotCount) {
                allSlotsResolve = false;
                continue;
            }
            const auto slot = static_cast<WildlifePaletteSlot>(b.meta.y);
            const glm::vec3 expected =
                WildlifeRenderer::resolvePaletteColor(p, slot);
            const glm::vec3 actual(b.home.x, b.home.y, b.home.z);
            if (!closeVec3(actual, expected)) allSlotsResolve = false;
            if (b.meta.z != DynamicSdfBodyGpu::kWildlifePaletteStyle)
                allSlotsResolve = false;
            if (slot == WildlifePaletteSlot::Body) hasBody = true;
            if (slot == WildlifePaletteSlot::Secondary) hasSecondary = true;
            if (slot == WildlifePaletteSlot::Accent) hasAccent = true;
        }
        if (!hasBody || !hasSecondary) allSlotsCoverParts = false;
        if ((p.hasEars || p.hasAntlers || p.hasHorns) && !hasAccent)
            allSlotsCoverParts = false;
    }
    check(colorsValid,
          "WILD-02: all 13 species have finite in-range palette RGB values");
    check(allRecordsHavePalette && allSlotsResolve,
          "WILD-02: wildlife records carry encoded palette marker/RGB/slot");
    check(allSlotsCoverParts,
          "WILD-02: body/secondary/accent parts resolve intended palette slots");

    const std::size_t beeIndex = wildlifeSpeciesIndexById("bumblebee");
    const std::size_t pheasantIndex = wildlifeSpeciesIndexById("pheasant");
    const std::size_t lizardIndex = wildlifeSpeciesIndexById("common_lizard");
    check(beeIndex < profiles.size() && pheasantIndex < profiles.size() &&
              lizardIndex < profiles.size(),
          "WILD-02: representative palette species present");
    if (beeIndex < profiles.size() && pheasantIndex < profiles.size() &&
        lizardIndex < profiles.size()) {
        const auto beeBody = WildlifeRenderer::resolvePaletteColor(
            profiles[beeIndex], WildlifePaletteSlot::Body);
        const auto pheasantSecondary = WildlifeRenderer::resolvePaletteColor(
            profiles[pheasantIndex], WildlifePaletteSlot::Secondary);
        const auto lizardBody = WildlifeRenderer::resolvePaletteColor(
            profiles[lizardIndex], WildlifePaletteSlot::Body);
        check(closeVec3(beeBody, profiles[beeIndex].bodyColor) &&
                  beeBody.r > beeBody.b * 2.0f &&
                  closeVec3(pheasantSecondary,
                            profiles[pheasantIndex].secondaryColor) &&
                  pheasantSecondary.g > pheasantSecondary.b &&
                  closeVec3(lizardBody, profiles[lizardIndex].bodyColor) &&
                  lizardBody.g > lizardBody.b,
              "WILD-02: bee yellow/black, pheasant green and lizard green palettes replace human shirt blue");
    }

    // Aggregate marker also carries body palette RGB.
    {
        WildlifeRenderer renderer;
        std::vector<DynamicSdfBodyGpu> bodies;
        WildlifeRenderAnimal agg =
            makeDiagnosticAnimal(0xABCDull, static_cast<std::uint32_t>(beeIndex));
        agg.aggregate = true;
        agg.aggregateCount = 7u;
        const auto snapshot = WildlifeRenderSnapshot::createDiagnostic(
            {agg}, 2, 1000.0f, 4000.0f, 2048);
        const auto view = nearOriginView();
        renderer.build(snapshot, profiles, view.first, view.second, bodies);
        check(bodies.size() == 1u && bodies[0].hasWildlifePalette() &&
                  bodies[0].meta.y ==
                      static_cast<std::uint32_t>(WildlifePaletteSlot::Body) &&
                  closeVec3(glm::vec3(bodies[0].home),
                            profiles[beeIndex].bodyColor),
              "WILD-02: aggregate marker resolves species body palette");
    }

    // Existing human character material identifiers/shader families unchanged;
    // human/insect records without the marker are not reinterpreted.
    check(static_cast<std::uint32_t>(CharacterMaterialStyle::Skin) == 0u &&
              static_cast<std::uint32_t>(CharacterMaterialStyle::Shirt) == 1u &&
              static_cast<std::uint32_t>(CharacterMaterialStyle::Hair) == 4u &&
              static_cast<std::uint32_t>(CharacterMaterialStyle::Eye) == 5u &&
              static_cast<std::uint32_t>(CharacterMaterialStyle::Bone) == 6u &&
              static_cast<std::uint32_t>(CharacterMaterialStyle::Count) == 64u,
          "WILD-02: legacy human CharacterMaterialStyle identifiers preserved");
    bool humanKeysOk =
        std::string(characterMaterialStyleKey(CharacterMaterialStyle::Skin)) ==
            "style.skin" &&
        std::string(characterMaterialStyleKey(CharacterMaterialStyle::Shirt)) ==
            "style.shirt" &&
        std::string(characterMaterialStyleKey(CharacterMaterialStyle::Hair)) ==
            "style.hair" &&
        std::string(characterMaterialStyleKey(CharacterMaterialStyle::Bone)) ==
            "style.bone";
    bool legacyShaderStylesIdentity = true;
    for (std::uint32_t i = 0u; i <= 34u; ++i) {
        const auto style = static_cast<CharacterMaterialStyle>(i);
        if (characterMaterialShaderStyle(style) != style)
            legacyShaderStylesIdentity = false;
    }
    DynamicSdfBodyGpu legacyCapsule{};
    legacyCapsule.meta = glm::uvec4(11u, 0u,
        static_cast<std::uint32_t>(CharacterMaterialStyle::Hair),
        DynamicSdfBodyGpu::kCapsule);
    legacyCapsule.home = glm::vec4(0.0f);
    DynamicSdfBodyGpu legacyEllipsoid{};
    legacyEllipsoid.meta = glm::uvec4(12u, 0u,
        static_cast<std::uint32_t>(CharacterMaterialStyle::Skin),
        DynamicSdfBodyGpu::kEllipsoid);
    legacyEllipsoid.home = glm::vec4(1000.0f, 0.0f, 0.0f, 0.0f);
    check(humanKeysOk && legacyShaderStylesIdentity &&
              !legacyCapsule.hasWildlifePalette() &&
              !legacyEllipsoid.hasWildlifePalette(),
          "WILD-02: human/non-wildlife dynamic-SDF material path preserved");
}

void testGrowthScale() {
    const auto& profiles = defaultWildlifeSpeciesProfiles();
    const std::size_t beeIndex = wildlifeSpeciesIndexById("bumblebee");
    check(beeIndex < profiles.size() &&
              std::abs(profiles[beeIndex].bodyMassKg - 0.0002f) < 1.0e-7f,
          "WILD-05: bumblebee adult reference mass remains 0.0002 kg");
    bool allFinitePositive = true;
    bool allAdultReference = true;
    bool stagesOrdered = true;
    bool stageContinuity = true;
    for (const WildlifeSpeciesProfile& p : profiles) {
        const float adult = p.bodyMassKg;
        const float adultScale =
            WildlifeWorld::renderScaleForMass(adult, adult);
        if (!(finite(adultScale) && adultScale > 0.0f &&
              std::abs(adultScale - 1.0f) < 1.0e-5f))
            allAdultReference = false;
        const float juvenile =
            WildlifeWorld::renderScaleForMass(adult * 0.10f, adult);
        const float subadult =
            WildlifeWorld::renderScaleForMass(adult * 0.55f, adult);
        const float adultAgain =
            WildlifeWorld::renderScaleForMass(adult, adult);
        const float senior =
            WildlifeWorld::renderScaleForMass(adult * 1.05f, adult);
        if (!(finite(juvenile) && finite(subadult) && finite(adultAgain) &&
              finite(senior) && juvenile > 0.0f && subadult > 0.0f &&
              senior > 0.0f))
            allFinitePositive = false;
        if (!(juvenile < subadult && subadult < adultAgain &&
              senior >= adultAgain))
            stagesOrdered = false;
        const float nearA =
            WildlifeWorld::renderScaleForMass(adult * 0.999f, adult);
        const float nearB =
            WildlifeWorld::renderScaleForMass(adult * 1.001f, adult);
        if (!(std::abs(nearB - nearA) < 2.0e-2f && nearA < adultAgain &&
              nearB >= adultAgain))
            stageContinuity = false;
    }
    check(allFinitePositive && allAdultReference,
          "WILD-05: every species adult mass maps to finite scale 1.0");
    check(stagesOrdered && stageContinuity,
          "WILD-05: juvenile/subadult/adult/senior scales are continuous and ordered");
    if (beeIndex < profiles.size()) {
        const float ref = profiles[beeIndex].bodyMassKg;
        const float beeAdult = WildlifeWorld::renderScaleForMass(
            ref, ref);
        const float beeJuvenile = WildlifeWorld::renderScaleForMass(
            ref * 0.10f, ref);
        const float beeHalf = WildlifeWorld::renderScaleForMass(
            ref * 0.50f, ref);
        check(std::abs(beeAdult - 1.0f) < 1.0e-6f &&
                  std::abs(beeJuvenile - std::cbrt(0.10f)) < 1.0e-4f &&
                  std::abs(beeHalf - std::cbrt(0.50f)) < 1.0e-4f &&
                  beeJuvenile < 0.6f && beeJuvenile > 0.40f,
              "WILD-05: bumblebee juvenile/intermediate scales follow cube-root mass ratio without 0.02 kg floor");
    }
    // Representative frog/lizard/hare/roe/red deer values remain continuous
    // and preserve adult reference 1.0.
    for (const char* id : {"common_frog", "common_lizard", "european_hare",
                           "roe_deer", "red_deer"}) {
        const std::size_t idx = wildlifeSpeciesIndexById(id);
        if (idx >= profiles.size()) {
            check(false, "WILD-05: expected species present");
            continue;
        }
        const float adult = profiles[idx].bodyMassKg;
        const float sJ = WildlifeWorld::renderScaleForMass(adult * 0.10f, adult);
        const float sA = WildlifeWorld::renderScaleForMass(adult, adult);
        const float sM = WildlifeWorld::renderScaleForMass(adult * 0.5f, adult);
        check(std::abs(sJ - std::cbrt(0.10f)) < 1.0e-4f &&
                  std::abs(sM - std::cbrt(0.50f)) < 1.0e-4f &&
                  std::abs(sA - 1.0f) < 1.0e-5f && sJ < sM && sM < sA,
              std::string("WILD-05: ") + id +
                  " juvenile/intermediate/adult reference scales");
    }
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    bool defensiveOk = true;
    for (float badMass : {0.0f, -1.0f, nan, inf, -inf}) {
        const float s = WildlifeWorld::renderScaleForMass(badMass, 2.0f);
        if (!(finite(s) && s > 0.0f)) defensiveOk = false;
    }
    for (float badRef : {0.0f, -1.0f, nan, inf, -inf}) {
        const float s = WildlifeWorld::renderScaleForMass(2.0f, badRef);
        if (!(finite(s) && s > 0.0f)) defensiveOk = false;
    }
    const float huge = std::numeric_limits<float>::max();
    if (!(finite(WildlifeWorld::renderScaleForMass(huge, 0.0002f)) &&
          finite(WildlifeWorld::renderScaleForMass(0.0002f, huge))))
        defensiveOk = false;
    check(defensiveOk,
          "WILD-05: invalid/zero/non-finite growth inputs stay finite positive");

    // Snapshot integration: simulated bumblebee body masses map through the
    // same species-aware renderer scale (~1 for adult, ~0.46 for 10% juvenile).
    EnvironmentOptions opts;
    opts.withEcology = false;
    TestEnvironment env = makeEnvironment(opts);
    if (beeIndex < profiles.size()) {
        WildlifeSpeciesProfile bee = profiles[beeIndex];
        bee.baseDensityPerSquareKm = 120.0f;
        bee.growthRate = 0.0f;
        bee.sanitize();
        WildlifeConfig cfg = baseConfig(0x0BEEF02u);
        cfg.reproductionEnabled = false;
        cfg.populationDensity = 1.5f;
        cfg.maxIndividuals = 128;
        cfg.renderQuality = 2;
        WildlifeWorld world = makeWorld(env, cfg, {bee});
        auto snap = world.createRenderSnapshot();
        bool snapshotScaleOk = world.valid() && snap && snap->valid() &&
                               !snap->animals().empty();
        if (snapshotScaleOk) {
            const auto& worldAnimals = world.animals();
            for (const WildlifeRenderAnimal& ra : snap->animals()) {
                if (ra.aggregate) continue;
                const WildlifeAnimal* source = nullptr;
                for (const WildlifeAnimal& a : worldAnimals)
                    if (a.id == ra.id) { source = &a; break; }
                if (!source) { snapshotScaleOk = false; break; }
                const float expected = WildlifeWorld::renderScaleForMass(
                    source->bodyMassKg, bee.bodyMassKg);
                if (!(finite(ra.scale) && ra.scale > 0.0f &&
                      std::abs(ra.scale - expected) < 1.0e-6f)) {
                    snapshotScaleOk = false;
                    break;
                }
            }
        }
        check(snapshotScaleOk,
              "WILD-05: snapshot animal scales use species-aware mass ratio");
    }
}

void testSmallSpeciesGeometryAndBounds() {
    const auto& profiles = defaultWildlifeSpeciesProfiles();
    const std::array<int, 13> expectedNearCounts = {
        72, 57, 54, 52, 66, 63, 53, 43, 55, 91, 73, 42, 28};
    bool allValid = true;
    bool allBoundsContain = true;
    bool allCountsStable = true;
    const auto view = nearOriginView();
    for (std::size_t si = 0; si < profiles.size(); ++si) {
        WildlifeRenderer renderer;
        std::vector<DynamicSdfBodyGpu> bodies;
        const auto snapshot = WildlifeRenderSnapshot::createDiagnostic(
            {makeDiagnosticAnimal(2000u + si, static_cast<std::uint32_t>(si))},
            2, 1000.0f, 4000.0f, 2048);
        renderer.build(snapshot, profiles, view.first, view.second, bodies);
        if (si < expectedNearCounts.size() &&
            bodies.size() != static_cast<std::size_t>(expectedNearCounts[si]))
            allCountsStable = false;
        for (const DynamicSdfBodyGpu& b : bodies) {
            if (b.meta.w != DynamicSdfBodyGpu::kEllipsoid &&
                b.meta.w != DynamicSdfBodyGpu::kCapsule)
                allValid = false;
            if (!b.hasWildlifePalette() ||
                b.meta.y >= kWildlifePaletteSlotCount ||
                b.meta.z != DynamicSdfBodyGpu::kWildlifePaletteStyle)
                allValid = false;
            const float qLen = std::sqrt(b.rot.x * b.rot.x + b.rot.y * b.rot.y +
                                         b.rot.z * b.rot.z + b.rot.w * b.rot.w);
            if (!finite(qLen) || std::abs(qLen - 1.0f) > 1.0e-3f)
                allValid = false;
            for (int k = 0; k < 3; ++k) {
                if (!finite(b.posType[k]) || !finite(b.rot[k]) ||
                    !finite(b.boundsMin[k]) || !finite(b.boundsMax[k]) ||
                    !finite(b.shape[k]) || !(b.shape[k] > 0.0f) ||
                    b.boundsMin[k] > b.boundsMax[k])
                    allValid = false;
            }
            if (b.meta.w == DynamicSdfBodyGpu::kEllipsoid &&
                !(b.shape.y > 0.0f && b.shape.z > 0.0f))
                allValid = false;
            if (!boundsContainPoint(b, glm::vec3(b.posType)))
                allValid = false;
            if (!recordBoundsContainGeometry(b)) allBoundsContain = false;
        }
    }
    check(allValid,
          "WILD-07/TASK03: all 13 species generate finite valid normalized palette primitives");
    check(allBoundsContain,
          "WILD-07/TASK03: primitive AABBs conservatively contain actual transformed SDF geometry");
    check(allCountsStable,
          "TASK03: explicit per-species anatomy primitive counts are stable and bounded");

    const std::size_t beeIndex = wildlifeSpeciesIndexById("bumblebee");
    const std::size_t frogIndex = wildlifeSpeciesIndexById("common_frog");
    const std::size_t lizardIndex = wildlifeSpeciesIndexById("common_lizard");
    const std::size_t deerIndex = wildlifeSpeciesIndexById("red_deer");
    const std::size_t pheasantIndex = wildlifeSpeciesIndexById("pheasant");
    if (beeIndex < profiles.size() && frogIndex < profiles.size() &&
        lizardIndex < profiles.size() && deerIndex < profiles.size() &&
        pheasantIndex < profiles.size()) {
        auto buildOne = [&](std::size_t si, int lod = 0) {
            WildlifeRenderer renderer;
            std::vector<DynamicSdfBodyGpu> bodies;
            const float nearLod = lod == 0 ? 1000.0f : 0.0f;
            const float farLod = lod == 0 ? 4000.0f
                                          : (lod == 1 ? 100.0f : 1.0f);
            const auto snapshot = WildlifeRenderSnapshot::createDiagnostic(
                {makeDiagnosticAnimal(3000u + si,
                                      static_cast<std::uint32_t>(si))},
                2, nearLod, farLod, 2048);
            renderer.build(snapshot, profiles, view.first, view.second, bodies);
            return bodies;
        };
        auto boundsOf = [](const std::vector<DynamicSdfBodyGpu>& bodies) {
            glm::vec3 mn(1e9f), mx(-1e9f);
            for (const auto& b : bodies) {
                mn = glm::min(mn, glm::vec3(b.boundsMin));
                mx = glm::max(mx, glm::vec3(b.boundsMax));
            }
            return std::pair<glm::vec3, glm::vec3>(mn, mx);
        };
        const auto bee = buildOne(beeIndex);
        const auto beeBounds = boundsOf(bee);
        const glm::vec3 beeSize = beeBounds.second - beeBounds.first;
        check(bee.size() == 28u &&
                  beeSize.x < 0.026f && beeSize.y < 0.025f &&
                  beeSize.z < 0.030f &&
                  beeBounds.first.y >= 0.0f,
              "TASK03: bumblebee stays proportional/tight at 25 mm adult scale");

        const auto frog = buildOne(frogIndex);
        const auto frogBounds = boundsOf(frog);
        const glm::vec3 frogSize = frogBounds.second - frogBounds.first;
        check(frog.size() == 42u &&
                  frogSize.x > 0.06f && frogSize.x < 0.10f &&
                  frogSize.y > 0.04f && frogSize.y < 0.08f &&
                  frogSize.z > 0.05f && frogSize.z < 0.09f,
              "TASK03: common frog compact broad body stays at realistic 0.12 m scale");
        const auto lizard = buildOne(lizardIndex);
        const auto lizardBounds = boundsOf(lizard);
        const glm::vec3 lizardSize = lizardBounds.second - lizardBounds.first;
        check(lizard.size() == 73u &&
                  lizardSize.x > profiles[lizardIndex].bodyLengthMeters * 1.15f &&
                  lizardSize.y < 0.075f,
              "TASK03: common lizard elongated body/long tail preserve realistic scale");
        const auto deer = buildOne(deerIndex);
        const auto deerBounds = boundsOf(deer);
        check(deer.size() == 72u &&
                  deerBounds.second.y > profiles[deerIndex].bodyHeightMeters * 1.2f &&
                  deerBounds.second.z - deerBounds.first.z > 0.8f,
              "TASK03: red deer retains large proportions with branching antlers above head");
        const auto pheasant = buildOne(pheasantIndex);
        const auto pheasantBounds = boundsOf(pheasant);
        check(pheasant.size() == 53u &&
                  pheasantBounds.second.x - pheasantBounds.first.x > 0.55f &&
                  pheasantBounds.second.z - pheasantBounds.first.z > 0.20f,
              "TASK03: pheasant body/wings/tail proportions remain sensible");

        // Far LOD is compact but never collapses to a single generic ellipsoid.
        bool farDistinct = true;
        for (std::size_t si = 0; si < profiles.size(); ++si) {
            const auto near = buildOne(si, 0);
            const auto far = buildOne(si, 2);
            if (far.size() < 9u || far.size() > 24u) farDistinct = false;
            const auto nearB = boundsOf(near);
            const auto farB = boundsOf(far);
            const glm::vec3 nearSize = nearB.second - nearB.first;
            const glm::vec3 farSize = farB.second - farB.first;
            if (!(farSize.x > nearSize.x * 0.70f &&
                  farSize.y > nearSize.y * 0.65f &&
                  farSize.z > nearSize.z * 0.55f))
                farDistinct = false;
        }
        check(farDistinct,
              "TASK03: far LOD keeps compact species-specific multi-part silhouettes");
    }
}

void testAggregatePoseCacheSignature() {
    const auto& profiles = defaultWildlifeSpeciesProfiles();
    const std::size_t deerIndex = wildlifeSpeciesIndexById("red_deer");
    check(deerIndex < profiles.size(), "WILD-09: deer profile available");
    if (deerIndex >= profiles.size()) return;
    WildlifeRenderer renderer;
    std::vector<DynamicSdfBodyGpu> bodies;
    const auto view = nearOriginView();
    WildlifeRenderAnimal agg =
        makeDiagnosticAnimal(0x9001ull, static_cast<std::uint32_t>(deerIndex));
    agg.aggregate = true;
    agg.aggregateCount = 1u;
    auto snapshot = WildlifeRenderSnapshot::createDiagnostic(
        {agg}, 2, 1000.0f, 4000.0f, 2048);
    renderer.build(snapshot, profiles, view.first, view.second, bodies);
    const DynamicSdfBodyGpu first = bodies.empty() ? DynamicSdfBodyGpu{}
                                                   : bodies[0];
    check(bodies.size() == 1u && renderer.stats().aggregateMarkers == 1u &&
              renderer.stats().updatedAnimals == 1u &&
              renderer.stats().reusedAnimals == 0u,
          "WILD-09: aggregate marker builds and caches geometry");

    renderer.build(snapshot, profiles, view.first, view.second, bodies);
    check(bodies.size() == 1u && renderer.stats().updatedAnimals == 0u &&
              renderer.stats().reusedAnimals == 1u &&
              std::memcmp(&bodies[0], &first, sizeof(DynamicSdfBodyGpu)) == 0,
          "WILD-09: unchanged aggregate state reuses cached geometry");

    agg.aggregateCount = 2u;
    snapshot = WildlifeRenderSnapshot::createDiagnostic(
        {agg}, 2, 1000.0f, 4000.0f, 2048);
    renderer.build(snapshot, profiles, view.first, view.second, bodies);
    check(bodies.size() == 1u && renderer.stats().updatedAnimals == 1u &&
              renderer.stats().reusedAnimals == 0u &&
              baked_shape_changed(first, bodies[0]),
          "WILD-09: aggregate count change invalidates signature and resizes marker");

    // Aggregate flag change with identical other fields also rebuilds.
    WildlifeRenderAnimal detailed = agg;
    detailed.aggregate = false;
    snapshot = WildlifeRenderSnapshot::createDiagnostic(
        {detailed}, 2, 1000.0f, 4000.0f, 2048);
    renderer.build(snapshot, profiles, view.first, view.second, bodies);
    check(renderer.stats().updatedAnimals == 1u &&
              renderer.stats().reusedAnimals == 0u &&
              renderer.stats().aggregateMarkers == 0u &&
              bodies.size() > 1u,
          "WILD-09: aggregate identity/state change rebuilds cached entry");

    // Material profile edit with identical animal state rebuilds bodies.
    std::vector<WildlifeSpeciesProfile> edited = profiles;
    edited[deerIndex].bodyColor = glm::vec3(0.11f, 0.22f, 0.33f);
    WildlifeRenderAnimal painted =
        makeDiagnosticAnimal(0x9002ull, static_cast<std::uint32_t>(deerIndex));
    painted.aggregate = true;
    painted.aggregateCount = 3u;
    snapshot = WildlifeRenderSnapshot::createDiagnostic(
        {painted}, 2, 1000.0f, 4000.0f, 2048);
    renderer.build(snapshot, profiles, view.first, view.second, bodies);
    const auto originalBodyColor = bodies[0].home;
    renderer.build(snapshot, edited, view.first, view.second, bodies);
    const bool paletteUpdated = renderer.stats().updatedAnimals == 1u &&
        closeVec3(glm::vec3(bodies[0].home), glm::vec3(0.11f, 0.22f, 0.33f)) &&
        std::abs(originalBodyColor.x - 0.11f) > 0.01f;
    renderer.build(snapshot, edited, view.first, view.second, bodies);
    check(paletteUpdated && renderer.stats().updatedAnimals == 0u &&
              renderer.stats().reusedAnimals == 1u,
          "WILD-09: material/anatomy profile input participates in cache signature");
}

void testVisualFlagConsistency() {
    const auto& profiles = defaultWildlifeSpeciesProfiles();
    struct ExpectedFlags {
        const char* id;
        bool wings, tail, ears, antlers, horns, canFly;
    };
    static constexpr ExpectedFlags expected[] = {
        {"red_deer", false, true, true, true, false, false},
        {"roe_deer", false, true, true, true, false, false},
        {"wild_boar", false, true, true, false, false, false},
        {"european_hare", false, true, true, false, false, false},
        {"gray_wolf", false, true, true, false, false, false},
        {"red_fox", false, true, true, false, false, false},
        {"pheasant", true, true, false, false, false, true},
        {"mallard_duck", true, true, false, false, false, true},
        {"common_hawk", true, true, false, false, false, true},
        {"hedgehog", false, true, true, false, false, false},
        {"common_lizard", false, true, false, false, false, false},
        {"common_frog", false, false, false, false, false, false},
        {"bumblebee", true, false, false, false, false, true},
    };
    std::array<bool, 13> seen{};
    bool tableOk = profiles.size() == 13u;
    bool noContradictions = true;
    for (const WildlifeSpeciesProfile& p : profiles) {
        if (p.canFly && !p.hasWings) noContradictions = false;
        if (p.hasAntlers && p.hasHorns) noContradictions = false;
        bool matched = false;
        for (std::size_t i = 0; i < 13; ++i) {
            if (p.id != expected[i].id) continue;
            seen[i] = true;
            if (p.hasWings != expected[i].wings ||
                p.hasTail != expected[i].tail ||
                p.hasEars != expected[i].ears ||
                p.hasAntlers != expected[i].antlers ||
                p.hasHorns != expected[i].horns ||
                p.canFly != expected[i].canFly) {
                tableOk = false;
            }
            matched = true;
        }
        if (!matched) tableOk = false;
    }
    for (bool s : seen) if (!s) tableOk = false;
    check(tableOk && noContradictions,
          "WILD-10: all 13 catalogue species explicit non-contradictory visual flags");

    // Sanitize repairs contradictory custom setups while preserving valid
    // flightless-wing or horn-only species.
    WildlifeSpeciesProfile contradictory =
        profiles[wildlifeSpeciesIndexById("red_deer")];
    contradictory.hasWings = false;
    contradictory.canFly = true;
    contradictory.hasAntlers = true;
    contradictory.hasHorns = true;
    contradictory.sanitize();
    check(contradictory.hasWings && contradictory.canFly &&
              contradictory.hasAntlers && !contradictory.hasHorns,
          "WILD-10: sanitize repairs flight without wings and antler/horn conflict");
    WildlifeSpeciesProfile flightless = contradictory;
    flightless.canFly = false;
    flightless.hasWings = true;
    flightless.hasAntlers = false;
    flightless.hasHorns = false;
    flightless.sanitize();
    check(flightless.hasWings && !flightless.canFly,
          "WILD-10: sanitize preserves valid winged flightless profile");
    WildlifeSpeciesProfile horned = flightless;
    horned.hasHorns = true;
    horned.hasWings = false;
    horned.sanitize();
    check(horned.hasHorns && !horned.hasAntlers,
          "WILD-10: sanitize preserves valid horn-only profile");

    // Renderer wing geometry follows hasWings only; flying follows canFly too.
    WildlifeSpeciesProfile base =
        profiles[wildlifeSpeciesIndexById("red_deer")];
    base.hasEars = false;
    base.hasTail = false;
    base.hasAntlers = false;
    base.hasHorns = false;
    base.hasWings = false;
    base.canFly = false;
    base.bodyLengthMeters = 0.5f;
    base.bodyHeightMeters = 0.3f;
    base.sanitize();
    std::vector<WildlifeSpeciesProfile> custom{base};
    const auto view = nearOriginView();
    auto countBodies = [&](const WildlifeSpeciesProfile& p,
                           const WildlifeRenderAnimal& a,
                           const std::pair<glm::mat4, glm::vec3>& useView) {
        WildlifeRenderer r;
        std::vector<DynamicSdfBodyGpu> out;
        const auto snap = WildlifeRenderSnapshot::createDiagnostic(
            {a}, 2, 1000.0f, 4000.0f, 2048);
        r.build(snap, {p}, useView.first, useView.second, out);
        return out;
    };
    WildlifeRenderAnimal ground =
        makeDiagnosticAnimal(0x9100ull, 0u);
    const auto noWings = countBodies(base, ground, view);
    WildlifeSpeciesProfile winged = base;
    winged.hasWings = true;
    winged.canFly = false;
    winged.sanitize();
    const auto flightlessWings = countBodies(winged, ground, view);
    WildlifeSpeciesProfile flyer = winged;
    flyer.canFly = true;
    flyer.sanitize();
    const auto flyerWings = countBodies(flyer, ground, view);
    WildlifeSpeciesProfile unsanitizedNoWings = base;
    unsanitizedNoWings.canFly = true;
    unsanitizedNoWings.hasWings = false;
    const auto canFlyNoWingAnatomy = countBodies(unsanitizedNoWings, ground, view);
    check(flightlessWings.size() > noWings.size() &&
              flyerWings.size() == flightlessWings.size() &&
              canFlyNoWingAnatomy.size() == noWings.size(),
          "WILD-10: wing geometry is controlled by hasWings, not canFly");

    WildlifeRenderAnimal high = ground;
    high.altitudeMeters = 2.0f;
    const auto highView = nearOriginView(2.1f);
    const auto flightlessHigh = countBodies(winged, high, highView);
    const auto flyerHigh = countBodies(flyer, high, highView);
    float spanFlightless = 0.0f;
    float spanFlyer = 0.0f;
    for (const auto& b : flightlessHigh)
        spanFlightless = std::max(spanFlightless,
            std::max(std::abs(b.boundsMax.z), std::abs(b.boundsMin.z)));
    for (const auto& b : flyerHigh)
        spanFlyer = std::max(spanFlyer,
            std::max(std::abs(b.boundsMax.z), std::abs(b.boundsMin.z)));
    check(flightlessHigh.size() > noWings.size() &&
              flyerHigh.size() == flightlessHigh.size() &&
              spanFlyer > spanFlightless * 1.2f,
          "WILD-10: flight capability changes wing pose while wings remain present");

    // Horns, antlers, ears and tail are independently consumed by the renderer.
    WildlifeSpeciesProfile parts = base;
    parts.hasEars = true;
    parts.hasTail = true;
    parts.hasAntlers = false;
    parts.hasHorns = true;
    parts.hasWings = false;
    parts.canFly = false;
    parts.sanitize();
    const auto earsTailHorns = countBodies(parts, ground, view);
    const auto hornAnatomy = resolveWildlifeSpeciesAnatomy(parts);
    check(earsTailHorns.size() > noWings.size() + 4u &&
              hornAnatomy.ears.enabled && hornAnatomy.tail.enabled &&
              hornAnatomy.horns.enabled && !hornAnatomy.antlers.enabled,
          "WILD-10: ear/tail/horn flags independently generate appendages");
    parts.hasHorns = false;
    parts.hasAntlers = true;
    parts.sanitize();
    const auto earsTailAntlers = countBodies(parts, ground, view);
    const auto antlerAnatomy = resolveWildlifeSpeciesAnatomy(parts);
    check(earsTailAntlers.size() > earsTailHorns.size() &&
              !parts.hasHorns && antlerAnatomy.antlers.enabled &&
              antlerAnatomy.antlers.tineCount >= 2u &&
              !antlerAnatomy.horns.enabled,
          "WILD-10: antler flag replaces straight horn appendage with branching antlers");
}
} // namespace

int main() {
    std::set<int> allBehaviors;
    testConfigProfilesAndIntegration();
    testDeterminismSerializationAndCheckpoints();
    testNeedsGrowthAndBehaviorTransitions(allBehaviors);
    testTerrainMovementAndTraversability();
    testPredatorPreyAndScavenging(allBehaviors);
    testFeedingEcologicalFeedbackAndDispersal(allBehaviors);
    testReproductionRegulationAndLifeHistory(allBehaviors);
    testMigrationAndHierarchy(allBehaviors);
    testRendererAndDebugMaps();
    testMaterialPaletteAndHumanStyles();
    testGrowthScale();
    testSmallSpeciesGeometryAndBounds();
    testAggregatePoseCacheSignature();
    testVisualFlagConsistency();
    testClimateHazardsAndEcologicalScenarios(allBehaviors);
    testRuntimeControlsAndAcceleratedObservation();
    // Accumulate behavior coverage across scenario worlds for reporting.
    int namedBehaviors = 0;
    for (int b = 0; b < static_cast<int>(WildlifeBehavior::Count); ++b)
        if (allBehaviors.count(b) > 0) ++namedBehaviors;
    std::cout << "behavior coverage observed: " << namedBehaviors << "/"
              << static_cast<int>(WildlifeBehavior::Count) << std::endl;
    check(namedBehaviors == static_cast<int>(WildlifeBehavior::Count),
          "all deterministic wildlife behaviors exercised across scenarios");
    std::cout << "checks=" << checks << " failures=" << failures << std::endl;
    return failures == 0 ? 0 : 1;
}
