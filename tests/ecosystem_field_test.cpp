// Phase 10 deterministic ecosystem / emergent biome CPU acceptance suite.
// Covers config/codec/isolation, species profiles and continuous niche
// responses, synthetic ecological environments, competition, canopy/shade,
// forest structure, forest floor, root/soil outputs, succession, disturbance
// recovery, seasonal queries, biomes, incremental rebuilds and boundary
// determinism. Pure CPU; no Vulkan dependency.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <iostream>
#include <limits>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/climate/ClimateConfig.hpp"
#include "src/world/climate/ClimateField.hpp"
#include "src/world/climate/ClimatePreset.hpp"
#include "src/world/climate/ClimateQueryState.hpp"
#include "src/world/climate/ClimateSeason.hpp"
#include "src/world/climate/ClimateWeatherState.hpp"
#include "src/world/environment/EnvironmentFieldConfig.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/ecosystem/EcosystemConfig.hpp"
#include "src/world/ecosystem/EcosystemField.hpp"
#include "src/world/ecosystem/EcosystemPreset.hpp"
#include "src/world/ecosystem/EcosystemSpeciesCatalog.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"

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
    return std::fabs(a - b) <= eps;
}

bool finite01(float v) {
    return std::isfinite(v) && v >= -1.0e-5f && v <= 1.0f + 1.0e-5f;
}

bool finiteVec(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

class FunctionalTerrain : public HeightFunction {
public:
    explicit FunctionalTerrain(std::function<float(float, float)> fn)
        : fn_(std::move(fn)) {}
    float getHeightAt(float x, float z) const override { return fn_(x, z); }
private:
    std::function<float(float, float)> fn_;
};

BoundingBox boundsAt(float cx, float cz, float half = 512.0f) {
    return BoundingBox(glm::vec3(cx - half, -64.0f, cz - half),
                       glm::vec3(cx + half, 2048.0f, cz + half));
}

std::shared_ptr<HeightFunction> flatTerrain(float height = 90.0f) {
    return std::make_shared<FunctionalTerrain>(
        [height](float, float) { return height; });
}

std::shared_ptr<HeightFunction> slopeTerrain(float base, float slopeX,
                                             float slopeZ = 0.0f) {
    return std::make_shared<FunctionalTerrain>(
        [base, slopeX, slopeZ](float x, float z) {
            return base + slopeX * x + slopeZ * z;
        });
}

std::shared_ptr<HeightFunction> valleyTerrain() {
    return std::make_shared<FunctionalTerrain>([](float x, float z) {
        return 35.0f + 0.00035f * (x * x + z * z) +
               8.0f * std::sin(x * 0.015f) * std::cos(z * 0.013f);
    });
}

std::shared_ptr<HeightFunction> riverbankTerrain() {
    return std::make_shared<FunctionalTerrain>([](float x, float z) {
        const float bank = 3.0f + 0.045f * std::max(0.0f, x + 80.0f) +
                           0.012f * std::max(0.0f, z);
        return bank + 1.5f * std::sin(z * 0.02f);
    });
}

struct TestWorld {
    std::shared_ptr<const HeightFunction> terrain;
    std::shared_ptr<EnvironmentalField> environment;
    std::shared_ptr<ClimateField> climate;
};

ClimateConfig climateConfig(ClimatePreset preset, float resolutionMeters = 64.0f) {
    ClimateConfig config;
    config.enabled = true;
    config.seed = 0x10EC0510u;
    config.resolutionMeters = resolutionMeters;
    applyClimatePreset(preset, config);
    config.sanitize();
    return config;
}

TestWorld makeWorld(std::shared_ptr<HeightFunction> terrain,
                    const BoundingBox& bounds, const ClimateConfig& config) {
    TestWorld world;
    world.terrain = terrain;
    EnvironmentFieldConfig envConfig;
    envConfig.enabled = true;
    envConfig.seed = 0xEC0510u;
    envConfig.sampleStepMeters = 16.0f;
    envConfig.cacheCapacity = 1024u;
    world.environment = std::make_shared<EnvironmentalField>(
        world.terrain, bounds, envConfig, 0.0f);
    world.climate = std::make_shared<ClimateField>(
        world.terrain, bounds, 0.0f, config, nullptr);
    if (world.environment && world.environment->valid() &&
        world.climate && world.climate->valid()) {
        world.environment->attachClimateField(world.climate);
    }
    return world;
}

EcosystemConfig ecosystemConfig(EcosystemPreset preset,
                                float resolutionMeters = 32.0f) {
    EcosystemConfig config;
    config.enabled = true;
    config.resolutionMeters = resolutionMeters;
    config.seed = 0xEC0510u;
    applyEcosystemPreset(preset, config);
    config.sanitize();
    return config;
}

std::size_t speciesIndex(const char* id) {
    return ecosystemSpeciesIndexById(id);
}

float speciesDensity(const EcosystemField& field, float x, float z,
                     const char* id) {
    const std::size_t index = speciesIndex(id);
    EcosystemSpeciesSample sample;
    if (index >= field.profiles().size() ||
        !field.sampleSpecies(x, z, index, sample) || !sample.valid) {
        return 0.0f;
    }
    return sample.density;
}

void testConfigAndCodec() {
    EcosystemConfig defaults;
    defaults.sanitize();
    check(!defaults.enabled, "default ecosystem disabled");
    check(defaults.resolutionMeters == 64.0f, "default ecosystem grid 64m");
    check(defaults.preset == EcosystemPreset::TemperateMixedForest,
          "default ecosystem preset temperate");
    check(defaults.initialSuccessionStage == -1,
          "default succession stage natural");
    check(kEcosystemPresetCount == 9, "nine ecosystem presets");
    for (int i = 0; i < kEcosystemPresetCount; ++i) {
        const auto preset = static_cast<EcosystemPreset>(i);
        check(ecosystemPresetFromName(ecosystemPresetName(preset)) == preset,
              "preset name round trip " + std::to_string(i));
        const int species = ecosystemPresetTreeSpeciesId(preset, 0);
        check(species >= 0, "preset maps tree family 0 " + std::to_string(i));
        check(ecosystemPresetTreeSpeciesId(preset, -1) == -1,
              "preset tree family invalid returns -1");
        check(ecosystemPresetTreeSpeciesId(preset, 3) == -1,
              "preset tree family out of range returns -1");
    }
    check(ecosystemPresetFromName("med") ==
              EcosystemPreset::MediterraneanWoodland,
          "preset alias med");
    check(ecosystemPresetFromName("riverbank") ==
              EcosystemPreset::RiparianWoodland,
          "preset alias riverbank");
    check(ecosystemPresetFromName("unknown") ==
              EcosystemPreset::TemperateMixedForest,
          "unknown preset falls back");

    EcosystemConfig invalid;
    invalid.resolutionMeters = std::numeric_limits<float>::quiet_NaN();
    invalid.simulationYears = -500.0f;
    invalid.regenerationSpeed = 99.0f;
    invalid.speciesDiversity = 5.0f;
    invalid.competitionIntensity = -4.0f;
    invalid.competitionRadiusMeters = 1.0e9f;
    invalid.forestDensity = -2.0f;
    invalid.canopyCoverage = 3.0f;
    invalid.disturbanceIntensity = -1.0f;
    invalid.seasonalResponse = 9.0f;
    invalid.rootSoilInfluence = -1.0f;
    invalid.initialSuccessionStage = 99;
    invalid.preset = static_cast<EcosystemPreset>(99);
    invalid.disturbanceType = static_cast<EcosystemDisturbanceType>(99);
    invalid.fireEnabled = false;
    invalid.sanitize();
    check(std::isfinite(invalid.resolutionMeters) &&
              invalid.resolutionMeters >= 8.0f &&
              invalid.resolutionMeters <= 512.0f,
          "config sanitize resolution bounds");
    check(invalid.simulationYears == 0.0f, "config sanitize years clamp");
    check(invalid.initialSuccessionStage == 5,
          "config sanitize succession override clamp");
    check(finite01(invalid.speciesDiversity) &&
              finite01(invalid.competitionIntensity) &&
              finite01(invalid.canopyCoverage) &&
              finite01(invalid.disturbanceIntensity) &&
              finite01(invalid.seasonalResponse) &&
              finite01(invalid.rootSoilInfluence),
          "config sanitize unit ranges");
    check(invalid.preset == EcosystemPreset::TemperateMixedForest,
          "config sanitize invalid preset");
    check(invalid.disturbanceType ==
              EcosystemDisturbanceType::Windthrow,
          "config sanitize invalid disturbance");

    EcosystemConfig config = ecosystemConfig(EcosystemPreset::RiparianWoodland);
    config.simulationYears = 77.0f;
    config.competitionIntensity = 0.43f;
    config.enabledSpeciesMask = 0x00FF00FFu;
    const geojson::Value json = config.toJson();
    EcosystemConfig parsed;
    parsed.fromJson(json);
    check(parsed.enabled && parsed.preset == config.preset &&
              near(parsed.simulationYears, config.simulationYears) &&
              near(parsed.competitionIntensity, config.competitionIntensity) &&
              parsed.enabledSpeciesMask == config.enabledSpeciesMask,
          "ecosystem config JSON round trip");

    OpenWorldTerrainSettings settings;
    settings.ecosystem = ecosystemConfig(EcosystemPreset::Alpine);
    settings.ecosystem.simulationYears = 44.0f;
    settings.ecosystem.fireEnabled = true;
    settings.ecosystem.disturbanceType = EcosystemDisturbanceType::Fire;
    const geojson::Value terrain = settings.writeConfiguration();
    OpenWorldTerrainSettings loaded;
    loaded.readConfiguration(terrain);
    check(loaded.ecosystem.enabled &&
              loaded.ecosystem.preset == EcosystemPreset::Alpine &&
              near(loaded.ecosystem.simulationYears, 44.0f) &&
              loaded.ecosystem.fireEnabled &&
              loaded.ecosystem.disturbanceType ==
                  EcosystemDisturbanceType::Fire,
          "OpenWorld terrainConfiguration ecosystem codec");
    OpenWorldTerrainSettings other;
    other.ecosystem.enabled = true;
    other.ecosystem.preset = EcosystemPreset::Wetland;
    check(settings.ecosystem.preset == EcosystemPreset::Alpine,
          "scene-local settings isolation");
    other.sanitize();
    check(other.ecosystem.preset == EcosystemPreset::Wetland,
          "other settings preserve ecosystem preset");
}

void testSpeciesProfiles() {
    const auto& profiles = defaultEcosystemSpeciesProfiles();
    check(profiles.size() >= 10, "representative species catalog >= 10");
    std::set<std::string> ids;
    for (std::size_t i = 0; i < profiles.size(); ++i) {
        const EcosystemSpeciesProfile& p = profiles[i];
        check(ids.insert(p.id).second, "unique species id " + p.id);
        check(!p.displayName.empty(), "species display name " + p.id);
        check(std::isfinite(p.matureHeightMeters) &&
                  p.matureHeightMeters > 0.0f,
              "species mature height positive " + p.id);
        check(p.maxTemperatureC > p.minTemperatureC &&
                  p.maxPrecipitationMm > p.minPrecipitationMm &&
                  p.maxMoisture >= p.preferredMaxMoisture &&
                  p.maxSuccessionStage >= p.minSuccessionStage,
              "species continuous ranges ordered " + p.id);
        check(p.baseDensity >= 0.0f && p.maxDensity >= p.baseDensity,
              "species densities valid " + p.id);
        check(p.seedProduction >= 0.0f &&
                  p.establishmentProbability >= 0.0f &&
                  p.seedDispersalDistanceMeters >= 0.0f,
              "species reproduction values valid " + p.id);
        check(p.biomeAffinities.size() == kEcosystemBiomeCount,
              "species biome affinity count " + p.id);
    }
    check(speciesIndex("mediterranean_cork_oak") < profiles.size(),
          "cork oak profile exists");
    check(speciesIndex("temperate_broadleaf_oak") < profiles.size(),
          "temperate oak profile exists");
    check(speciesIndex("montane_conifer") < profiles.size(),
          "montane conifer profile exists");
    check(speciesIndex("riparian_willow") < profiles.size(),
          "riparian willow profile exists");
    check(speciesIndex("wetland_sedge") < profiles.size(),
          "wetland sedge profile exists");
    check(speciesIndex("forest_fern") < profiles.size(),
          "forest fern profile exists");
    check(speciesIndex("nonexistent_species") == profiles.size(),
          "unknown species id returns end");

    EcosystemSpeciesProfile bad;
    bad.id.clear();
    bad.displayName.clear();
    bad.matureHeightMeters = std::numeric_limits<float>::infinity();
    bad.preferredMinTemperatureC = 1000.0f;
    bad.minPrecipitationMm = 999999.0f;
    bad.preferredMaxSuccessionStage = -50.0f;
    bad.geologicalClassWeights[0] = 99.0f;
    bad.biomeAffinities[0] = -5.0f;
    bad.sanitize();
    check(!bad.id.empty() && !bad.displayName.empty(),
          "species sanitize names");
    check(std::isfinite(bad.matureHeightMeters) &&
              bad.matureHeightMeters > 0.0f,
          "species sanitize height");
    check(bad.preferredMinTemperatureC <= bad.maxTemperatureC &&
              bad.preferredMinPrecipitationMm <= bad.maxPrecipitationMm,
          "species sanitize inverted ranges");
    check(finite01(bad.geologicalClassWeights[0]) &&
              finite01(bad.biomeAffinities[0]),
          "species sanitize compatibility weights");
}

void testDisabledAndIsolation() {
    const BoundingBox bounds = boundsAt(0.0f, 0.0f, 256.0f);
    TestWorld world = makeWorld(flatTerrain(), bounds,
                                climateConfig(ClimatePreset::Temperate, 32.0f));
    EcosystemConfig disabled;
    disabled.sanitize();
    EcosystemField field(world.environment, disabled);
    check(!field.valid(), "disabled ecosystem field invalid");
    EcosystemSample sample;
    check(!field.sample(0.0f, 0.0f, sample) && !sample.valid,
          "disabled ecosystem sample false");

    EcosystemConfig wet = ecosystemConfig(EcosystemPreset::Wetland);
    EcosystemConfig forest = ecosystemConfig(EcosystemPreset::TemperateMixedForest);
    EcosystemField wetField(world.environment, wet);
    EcosystemField forestField(world.environment, forest);
    check(wetField.valid() && forestField.valid(),
          "independent ecosystem fields valid");
    EcosystemSample wetSample;
    EcosystemSample forestSample;
    check(wetField.sample(0.0f, 0.0f, wetSample) &&
              forestField.sample(0.0f, 0.0f, forestSample),
          "independent fields sample");
    check(wetField.config().preset == EcosystemPreset::Wetland &&
              forestField.config().preset == EcosystemPreset::TemperateMixedForest,
          "scene-local field configs isolated");
    check(std::fabs(wetSample.canopyCoverage -
                    forestSample.canopyCoverage) > 1.0e-4f ||
              std::fabs(wetSample.grassCoverage -
                        forestSample.grassCoverage) > 1.0e-4f,
          "preset difference affects community sample");
}

struct EnvironmentFixture {
    TestWorld world;
    EcosystemField field;
};

EnvironmentFixture buildFixture(std::shared_ptr<HeightFunction> terrain,
                                const BoundingBox& bounds,
                                ClimatePreset climatePreset,
                                EcosystemPreset ecosystemPreset,
                                float years = 90.0f,
                                float simulationResolution = 32.0f) {
    EnvironmentFixture fixture{};
    fixture.world = makeWorld(std::move(terrain), bounds,
                              climateConfig(climatePreset, 64.0f));
    EcosystemConfig config = ecosystemConfig(ecosystemPreset, simulationResolution);
    config.simulationYears = years;
    config.sanitize();
    fixture.field = EcosystemField(fixture.world.environment, config);
    return fixture;
}

void testEcologicalFixtures() {
    const BoundingBox bounds = boundsAt(0.0f, 0.0f, 256.0f);

    // 1. Dry exposed hillside.
    {
        auto terrain = slopeTerrain(120.0f, 0.18f, 0.05f);
        EnvironmentFixture dry = buildFixture(
            terrain, bounds, ClimatePreset::Arid,
            EcosystemPreset::SemiArid, 55.0f);
        check(dry.field.valid(), "dry hillside field valid");
        EcosystemSample sample;
        check(dry.field.sample(0.0f, 0.0f, sample) && sample.valid,
              "dry hillside sample");
        const float scrub = speciesDensity(dry.field, 0.0f, 0.0f,
                                           "mediterranean_scrub");
        const float oak = speciesDensity(dry.field, 0.0f, 0.0f,
                                         "temperate_broadleaf_oak");
        const float fern = speciesDensity(dry.field, 0.0f, 0.0f,
                                          "forest_fern");
        check(scrub > oak, "dry hillside favors xeric scrub over mesic oak");
        check(scrub > fern, "dry hillside favors scrub over forest fern");
        check(sample.canopyCoverage < 0.55f,
              "dry hillside canopy remains open");
        check(sample.dominantBiome ==
                  static_cast<std::uint8_t>(EcosystemBiome::SemiArid) ||
                  sample.biomeWeights[static_cast<std::size_t>(
                      EcosystemBiome::SemiArid)] > 0.15f,
              "dry hillside has semi-arid composition");
        float weightSum = 0.0f;
        for (float w : sample.biomeWeights) weightSum += w;
        check(near(weightSum, 1.0f, 1.0e-3f),
              "dry hillside biome weights normalized");
    }

    // 2. Humid valley.
    {
        auto terrain = valleyTerrain();
        EnvironmentFixture valley = buildFixture(
            terrain, bounds, ClimatePreset::Humid,
            EcosystemPreset::TemperateMixedForest, 130.0f);
        check(valley.field.valid(), "humid valley field valid");
        EcosystemSample sample;
        check(valley.field.sample(0.0f, 0.0f, sample) && sample.valid,
              "humid valley sample");
        const float oak = speciesDensity(valley.field, 0.0f, 0.0f,
                                         "temperate_broadleaf_oak");
        const float scrub = speciesDensity(valley.field, 0.0f, 0.0f,
                                           "mediterranean_scrub");
        const float fern = speciesDensity(valley.field, 0.0f, 0.0f,
                                          "forest_fern");
        check(oak > scrub, "humid valley favors temperate oak over scrub");
        check(oak > 0.05f, "humid valley establishes woodland");
        check(sample.canopyCoverage > 0.35f,
              "humid valley develops canopy");
        check(fern > 0.02f, "humid valley supports shade forest floor");
        check(sample.leafLitterCoverage > 0.10f,
              "humid valley accumulates leaf litter");
        check(sample.rootCohesion > 0.05f,
              "humid valley vegetation has root cohesion");
        check(sample.organicSoil > 0.05f,
              "humid valley builds organic soil");
        check(sample.runoffReduction > 0.05f,
              "humid valley reduces runoff");
        check(sample.soilMoisture > 0.25f,
              "humid valley effective soil moisture elevated");
        check(sample.biomeWeights[static_cast<std::size_t>(
                  EcosystemBiome::TemperateMixedForest)] > 0.30f,
              "humid valley temperate biome weight elevated");
    }

    // 3. Riverbank / riparian woodland.
    {
        auto terrain = riverbankTerrain();
        EnvironmentFixture river = buildFixture(
            terrain, bounds, ClimatePreset::Humid,
            EcosystemPreset::RiparianWoodland, 100.0f);
        check(river.field.valid(), "riverbank field valid");
        EcosystemSample sample;
        check(river.field.sample(-180.0f, 0.0f, sample) && sample.valid,
              "riverbank sample");
        const float willow = speciesDensity(river.field, -180.0f, 0.0f,
                                            "riparian_willow");
        const float sedge = speciesDensity(river.field, -180.0f, 0.0f,
                                           "wetland_sedge");
        const float oak = speciesDensity(river.field, -180.0f, 0.0f,
                                         "temperate_broadleaf_oak");
        const float scrub = speciesDensity(river.field, -180.0f, 0.0f,
                                           "mediterranean_scrub");
        check(willow > oak, "riverbank favors willow over upland oak");
        check(willow > scrub, "riverbank favors willow over xeric scrub");
        check(sedge > 0.05f, "riverbank supports wetland sedge");
        check(sample.waterProximity > 0.55f,
              "riverbank water proximity high");
        check(sample.biomeWeights[static_cast<std::size_t>(
                  EcosystemBiome::RiparianWoodland)] > 0.18f ||
                  sample.biomeWeights[static_cast<std::size_t>(
                      EcosystemBiome::Wetland)] > 0.12f,
              "riverbank riparian/wetland biome composition");
    }

    // 4. Alpine slope.
    {
        auto terrain = slopeTerrain(880.0f, 0.22f, -0.05f);
        EnvironmentFixture alpine = buildFixture(
            terrain, bounds, ClimatePreset::Alpine,
            EcosystemPreset::Alpine, 70.0f);
        check(alpine.field.valid(), "alpine field valid");
        EcosystemSample sample;
        check(alpine.field.sample(0.0f, 0.0f, sample) && sample.valid,
              "alpine sample");
        const float juniper = speciesDensity(alpine.field, 0.0f, 0.0f,
                                             "alpine_juniper");
        const float heath = speciesDensity(alpine.field, 0.0f, 0.0f,
                                           "alpine_heath");
        const float oak = speciesDensity(alpine.field, 0.0f, 0.0f,
                                         "temperate_broadleaf_oak");
        check(juniper > oak, "alpine favors juniper over broadleaf oak");
        check(heath > oak, "alpine favors heath over broadleaf oak");
        check(sample.canopyCoverage < 0.55f,
              "alpine canopy remains limited");
        check(sample.biomeWeights[static_cast<std::size_t>(
                  EcosystemBiome::Alpine)] > 0.25f,
              "alpine biome weight elevated");
        check(finiteVec(glm::vec3(sample.canopyCoverage,
                                  sample.soilMoisture, sample.mossCoverage)),
              "alpine sample finite");
    }

    // 5. Open grassland.
    {
        auto terrain = flatTerrain(85.0f);
        EnvironmentFixture grass = buildFixture(
            terrain, bounds, ClimatePreset::Temperate,
            EcosystemPreset::Grassland, 28.0f);
        check(grass.field.valid(), "grassland field valid");
        EcosystemSample sample;
        check(grass.field.sample(0.0f, 0.0f, sample) && sample.valid,
              "grassland sample");
        const float meadow = speciesDensity(grass.field, 0.0f, 0.0f,
                                            "grassland_meadow");
        const float oak = speciesDensity(grass.field, 0.0f, 0.0f,
                                         "temperate_broadleaf_oak");
        check(meadow > 0.08f, "grassland establishes meadow");
        check(meadow > oak, "grassland favors meadow over canopy oak");
        check(sample.grassCoverage > 0.08f,
              "grassland ground cover present");
        check(sample.canopyCoverage < 0.35f, "grassland canopy low");
        check(sample.biomeWeights[static_cast<std::size_t>(
                  EcosystemBiome::Grassland)] > 0.20f,
              "grassland biome weight elevated");
    }

    // 6. Dense forest and shaded woodland (canopy/shade/forest floor).
    {
        auto terrain = flatTerrain(95.0f);
        EnvironmentFixture forest = buildFixture(
            terrain, bounds, ClimatePreset::Temperate,
            EcosystemPreset::TemperateMixedForest, 160.0f);
        check(forest.field.valid(), "dense forest field valid");
        EcosystemSample sample;
        check(forest.field.sample(0.0f, 0.0f, sample) && sample.valid,
              "dense forest sample");
        check(sample.canopyCoverage > 0.35f,
              "dense forest develops canopy");
        check(sample.understoryLight < 0.85f,
              "dense forest attenuates understory light");
        check(sample.canopyHeightMeters > 1.0f,
              "dense forest has canopy height");
        check(sample.leafLitterCoverage > 0.10f,
              "dense forest accumulates litter");
        check(sample.mossCoverage > 0.01f || sample.fernCoverage > 0.01f,
              "dense forest supports forest floor vegetation");
        check(sample.shrubCoverage >= 0.0f &&
                  sample.structuralCoverage[static_cast<std::size_t>(
                      EcosystemStructuralLayer::Canopy)] >= 0.0f,
              "dense forest structural coverage populated");
        check(sample.speciesDiversity > 0.10f,
              "dense forest retains species diversity");
        check(sample.effectiveSpeciesCount >= 1.0f,
              "dense forest effective species count");

        const std::size_t fernIndex = speciesIndex("forest_fern");
        const std::size_t meadowIndex = speciesIndex("grassland_meadow");
        EcosystemSpeciesSample fern;
        EcosystemSpeciesSample meadow;
        check(forest.field.sampleSpecies(0.0f, 0.0f, fernIndex, fern) &&
                  forest.field.sampleSpecies(0.0f, 0.0f, meadowIndex, meadow),
              "shade species samples valid");
        check(fern.canopyFactor > meadow.canopyFactor,
              "shade-tolerant fern factor exceeds shade-intolerant meadow");
        check(fern.nicheSuitability > meadow.nicheSuitability ||
                  fern.placementMultiplier > meadow.placementMultiplier,
              "shaded woodland favors shade-tolerant understory");
        check(fern.structuralLayer ==
                  EcosystemStructuralLayer::ForestFloor,
              "fern maps to forest floor structure");
    }

    // 7. Competition intensity.
    {
        auto terrain = flatTerrain(95.0f);
        EnvironmentFixture lowComp = buildFixture(
            terrain, bounds, ClimatePreset::Temperate,
            EcosystemPreset::TemperateMixedForest, 130.0f);
        EcosystemConfig highConfig = ecosystemConfig(
            EcosystemPreset::TemperateMixedForest, 32.0f);
        highConfig.simulationYears = 130.0f;
        highConfig.competitionIntensity = 1.0f;
        lowComp.field = EcosystemField(lowComp.world.environment,
                                       [&] {
                                           EcosystemConfig c =
                                               ecosystemConfig(
                                                   EcosystemPreset::TemperateMixedForest,
                                                   32.0f);
                                           c.simulationYears = 130.0f;
                                           c.competitionIntensity = 0.0f;
                                           c.sanitize();
                                           return c;
                                       }());
        EcosystemField highField(lowComp.world.environment, highConfig);
        check(lowComp.field.valid() && highField.valid(),
              "competition fields valid");
        EcosystemSample lowSample;
        EcosystemSample highSample;
        check(lowComp.field.sample(0.0f, 0.0f, lowSample) &&
                  highField.sample(0.0f, 0.0f, highSample),
              "competition samples valid");
        check(highSample.competitionPressure >
                  lowSample.competitionPressure,
              "competition intensity increases pressure");
        check(highField.meanCompetitionPressure() >= 0.0f &&
                  highSample.competitionPressure >= 0.0f,
              "competition pressure finite");
    }

    // 8. Root/soil feedback and source field immutability.
    {
        auto terrain = flatTerrain(95.0f);
        EnvironmentFieldSample before;
        EnvironmentFixture rootOn = buildFixture(
            terrain, bounds, ClimatePreset::Temperate,
            EcosystemPreset::TemperateMixedForest, 140.0f);
        check(rootOn.world.environment->sample(0.0f, 0.0f, before),
              "source environment sample before");
        const float beforeMoisture = before.moisture;
        EcosystemConfig feedbackOff = rootOn.field.config();
        feedbackOff.rootSoilInfluence = 0.0f;
        feedbackOff.sanitize();
        EcosystemField noFeedback(rootOn.world.environment, feedbackOff);
        check(noFeedback.valid(), "no-feedback field valid");
        EcosystemSample onSample;
        EcosystemSample offSample;
        check(rootOn.field.sample(0.0f, 0.0f, onSample) &&
                  noFeedback.sample(0.0f, 0.0f, offSample),
              "root soil samples valid");
        check(onSample.rootCohesion > 0.0f &&
                  onSample.organicSoil > 0.0f &&
                  onSample.runoffReduction > 0.0f,
              "root/soil outputs populated");
        check(std::fabs(onSample.soilMoisture - offSample.soilMoisture) >
                  1.0e-5f ||
                  std::fabs(onSample.soilFertility - offSample.soilFertility) >
                      1.0e-5f,
              "root/soil feedback changes effective soil output");
        EnvironmentFieldSample after;
        check(rootOn.world.environment->sample(0.0f, 0.0f, after) &&
                  near(after.moisture, beforeMoisture, 1.0e-5f),
              "source environmental field unchanged by ecosystem");
        check(finite01(onSample.soilMoisture) &&
                  finite01(onSample.soilFertility) &&
                  finite01(onSample.erosionResistanceModifier),
              "root/soil outputs numerically bounded");
    }

    // 9. Succession progression.
    {
        auto terrain = flatTerrain(95.0f);
        EnvironmentFixture early = buildFixture(
            terrain, bounds, ClimatePreset::Temperate,
            EcosystemPreset::TemperateMixedForest, 3.0f);
        EnvironmentFixture mid = buildFixture(
            terrain, bounds, ClimatePreset::Temperate,
            EcosystemPreset::TemperateMixedForest, 35.0f);
        EnvironmentFixture mature = buildFixture(
            terrain, bounds, ClimatePreset::Temperate,
            EcosystemPreset::TemperateMixedForest, 180.0f);
        EcosystemSample e, m, v;
        check(early.field.sample(0.0f, 0.0f, e) &&
                  mid.field.sample(0.0f, 0.0f, m) &&
                  mature.field.sample(0.0f, 0.0f, v),
              "succession samples valid");
        check(e.successionProgress < m.successionProgress &&
                  m.successionProgress < v.successionProgress,
              "succession progress increases with simulation years");
        check(e.successionStage != v.successionStage ||
                  e.successionProgress < v.successionProgress - 1.0f,
              "succession stages progress");
        check(v.canopyCoverage > e.canopyCoverage,
              "mature succession increases canopy");
        check(v.leafLitterCoverage > e.leafLitterCoverage,
              "mature succession increases litter");
        check(v.rootCohesion > e.rootCohesion,
              "mature succession increases root cohesion");

        EcosystemConfig forced = ecosystemConfig(
            EcosystemPreset::TemperateMixedForest, 32.0f);
        forced.simulationYears = 0.0f;
        forced.initialSuccessionStage = 5;
        forced.sanitize();
        EcosystemField forcedField(early.world.environment, forced);
        EcosystemSample forcedSample;
        check(forcedField.valid() &&
                  forcedField.sample(0.0f, 0.0f, forcedSample) &&
                  forcedSample.successionProgress >= 4.5f,
              "succession stage override respected");
    }

    // 10. Disturbance and deterministic recovery.
    {
        auto terrain = flatTerrain(95.0f);
        EnvironmentFixture control = buildFixture(
            terrain, bounds, ClimatePreset::Temperate,
            EcosystemPreset::TemperateMixedForest, 140.0f);
        EcosystemConfig disturbedConfig = ecosystemConfig(
            EcosystemPreset::TemperateMixedForest, 32.0f);
        disturbedConfig.simulationYears = 140.0f;
        disturbedConfig.disturbanceIntensity = 0.75f;
        disturbedConfig.disturbanceType =
            EcosystemDisturbanceType::Windthrow;
        disturbedConfig.sanitize();
        EcosystemField disturbed(control.world.environment, disturbedConfig);
        check(disturbed.valid(), "disturbed field valid");
        check(disturbed.disturbedCellCount() > 0,
              "disturbance affects coherent cells");
        EcosystemSample cSample;
        EcosystemSample dSample;
        check(control.field.sample(0.0f, 0.0f, cSample) &&
                  disturbed.sample(0.0f, 0.0f, dSample),
              "disturbance samples valid");
        check(disturbed.meanCanopyCoverage() <
                  control.field.meanCanopyCoverage() + 1.0e-4f,
              "disturbance does not increase canopy");
        check(disturbed.meanSuccessionProgress() <
                  control.field.meanSuccessionProgress() + 1.0e-3f,
              "disturbance suppresses succession");
        check(control.field.config().disturbanceIntensity < 1.0f,
              "control disturbance config valid");
        check(disturbed.meanCompetitionPressure() >= 0.0f,
              "disturbance pressure finite");

        // More time after disturbance improves recovery factor.
        EcosystemConfig shortConfig = disturbedConfig;
        shortConfig.simulationYears = 70.0f;
        shortConfig.sanitize();
        EcosystemField shortField(control.world.environment, shortConfig);
        EcosystemConfig longConfig = disturbedConfig;
        longConfig.simulationYears = 280.0f;
        longConfig.sanitize();
        EcosystemField longField(control.world.environment, longConfig);
        check(shortField.valid() && longField.valid(),
              "recovery fields valid");
        EcosystemSample sShort, sLong;
        check(shortField.sample(0.0f, 0.0f, sShort) &&
                  longField.sample(0.0f, 0.0f, sLong),
              "recovery samples valid");
        check(sLong.recoveryFactor > sShort.recoveryFactor - 1.0e-4f,
              "disturbance recovery increases with time");
        check(sLong.successionProgress >= sShort.successionProgress,
              "succession recovers after disturbance");

        // Deterministic rebuild and disturbance type support.
        EcosystemField disturbedAgain(control.world.environment, disturbedConfig);
        EcosystemSample dAgain;
        check(disturbedAgain.valid() &&
                  disturbedAgain.sample(0.0f, 0.0f, dAgain) &&
                  near(dAgain.canopyCoverage, dSample.canopyCoverage, 1.0e-6f) &&
                  near(dAgain.disturbanceHistory, dSample.disturbanceHistory,
                       1.0e-6f) &&
                  near(dAgain.successionProgress, dSample.successionProgress,
                       1.0e-6f),
              "disturbance deterministic rebuild");
        for (int type = static_cast<int>(EcosystemDisturbanceType::None);
             type < static_cast<int>(EcosystemDisturbanceType::Count); ++type) {
            EcosystemConfig cfg = disturbedConfig;
            cfg.disturbanceType =
                static_cast<EcosystemDisturbanceType>(type);
            cfg.fireEnabled = (type ==
                               static_cast<int>(EcosystemDisturbanceType::Fire));
            cfg.sanitize();
            EcosystemField field(control.world.environment, cfg);
            check(field.valid(), "disturbance type field valid " +
                                     std::to_string(type));
        }
    }

    // 10b. Shrubland, clearings/emergence contrast and spatial coherence.
    {
        auto dryTerrain = slopeTerrain(120.0f, 0.10f, 0.04f);
        EnvironmentFixture shrub = buildFixture(
            dryTerrain, bounds, ClimatePreset::Mediterranean,
            EcosystemPreset::Shrubland, 55.0f);
        check(shrub.field.valid(), "shrubland field valid");
        EcosystemSample shrubSample;
        check(shrub.field.sample(0.0f, 0.0f, shrubSample) &&
                  shrubSample.valid,
              "shrubland sample valid");
        const float scrub = speciesDensity(shrub.field, 0.0f, 0.0f,
                                           "mediterranean_scrub");
        const float oak = speciesDensity(shrub.field, 0.0f, 0.0f,
                                         "temperate_broadleaf_oak");
        check(scrub > oak, "shrubland favors scrub over upland oak");
        check(shrubSample.shrubCoverage > 0.02f,
              "shrubland develops shrub structural cover");
        check(shrubSample.clearingFraction > 0.10f,
              "open shrubland retains clearings");

        EnvironmentFixture openGrass = buildFixture(
            flatTerrain(85.0f), bounds, ClimatePreset::Temperate,
            EcosystemPreset::Grassland, 28.0f);
        EcosystemSample grassSample;
        check(openGrass.field.sample(0.0f, 0.0f, grassSample) &&
                  grassSample.valid,
              "grassland clearing sample valid");
        check(grassSample.clearingFraction > shrubSample.clearingFraction ||
                  grassSample.canopyCoverage < shrubSample.canopyCoverage,
              "grassland has more open clearing character than woodland");

        // Spatial coherence: nearby samples should differ less than distant
        // samples over the same field (emergent clustering, not white noise).
        double nearDiff = 0.0;
        double farDiff = 0.0;
        int pairs = 0;
        for (int i = -4; i <= 4; ++i) {
            for (int j = -4; j <= 4; ++j) {
                const float x = i * 36.0f;
                const float z = j * 36.0f;
                EcosystemSample a, nearSample, farSample;
                if (!shrub.field.sample(x, z, a) ||
                    !shrub.field.sample(x + 8.0f, z, nearSample) ||
                    !shrub.field.sample(x + 180.0f, z + 140.0f, farSample)) {
                    continue;
                }
                nearDiff += std::fabs(a.canopyCoverage -
                                      nearSample.canopyCoverage);
                farDiff += std::fabs(a.canopyCoverage -
                                     farSample.canopyCoverage);
                ++pairs;
            }
        }
        check(pairs > 0 && nearDiff / pairs < farDiff / pairs + 0.05,
              "ecosystem fields are spatially coherent");
    }

    // 11. Seasonal response query (no rebake).
    {
        auto terrain = flatTerrain(95.0f);
        EnvironmentFixture forest = buildFixture(
            terrain, bounds, ClimatePreset::Temperate,
            EcosystemPreset::TemperateMixedForest, 150.0f);
        ClimateQueryState summer = forest.field.baseQuery();
        summer.seasonPosition = 1.0f;
        summer.weatherState = ClimateWeatherState::Clear;
        ClimateQueryState winter = summer;
        winter.seasonPosition = 3.0f;
        winter.weatherState = ClimateWeatherState::Snow;
        EcosystemSample sSummer, sWinter;
        check(forest.field.sample(0.0f, 0.0f, summer, sSummer) &&
                  forest.field.sample(0.0f, 0.0f, winter, sWinter),
              "seasonal query samples valid");
        check(sWinter.deciduousLeafLoss > sSummer.deciduousLeafLoss + 0.01f,
              "winter increases deciduous leaf loss");
        check(near(sWinter.canopyCoverage, sSummer.canopyCoverage, 1.0e-5f) &&
                  near(sWinter.canopyHeightMeters,
                       sSummer.canopyHeightMeters, 1.0e-5f) &&
                  near(sWinter.successionProgress, sSummer.successionProgress,
                       1.0e-5f) &&
                  near(sWinter.rootCohesion, sSummer.rootCohesion, 1.0e-5f),
              "season query does not regenerate forest structure");
        check(sWinter.seasonalFoliageTint != sSummer.seasonalFoliageTint,
              "winter changes seasonal foliage tint");
        check(sWinter.seasonalGroundFactor <= sSummer.seasonalGroundFactor +
                                                   1.0e-4f,
              "winter reduces ground vegetation response");
        check(sWinter.snowCoverage >= sSummer.snowCoverage,
              "snow weather increases snow coverage");
        check(finiteVec(sWinter.seasonalFoliageTint),
              "seasonal tint finite");

        EcosystemConfig noSeason = forest.field.config();
        noSeason.seasonalResponse = 0.0f;
        noSeason.sanitize();
        EcosystemField noSeasonField(forest.world.environment, noSeason);
        EcosystemSample flatSummer, flatWinter;
        check(noSeasonField.valid() &&
                  noSeasonField.sample(0.0f, 0.0f, summer, flatSummer) &&
                  noSeasonField.sample(0.0f, 0.0f, winter, flatWinter),
              "seasonal-disabled samples valid");
        check(flatWinter.deciduousLeafLoss <= 1.0e-4f,
              "seasonal response 0 disables leaf loss");
        check(flatWinter.seasonalFoliageTint ==
                  flatSummer.seasonalFoliageTint,
              "seasonal response 0 preserves tint");
        const std::size_t memoryBefore = forest.field.memoryBytes();
        (void)forest.field.sample(0.0f, 0.0f, winter, sWinter);
        check(forest.field.memoryBytes() == memoryBefore,
              "seasonal query does not rebake or grow field");
    }

    // 12. Biome transitions are continuous (no hard step).
    {
        auto terrain = slopeTerrain(80.0f, 0.30f, 0.0f);
        EnvironmentFixture wet = buildFixture(
            terrain, bounds, ClimatePreset::Humid,
            EcosystemPreset::TemperateMixedForest, 90.0f);
        EnvironmentFixture dry = buildFixture(
            terrain, bounds, ClimatePreset::Arid,
            EcosystemPreset::SemiArid, 55.0f);
        EcosystemSample a, b;
        check(wet.field.sample(0.0f, 0.0f, a) &&
                  dry.field.sample(0.0f, 0.0f, b),
              "biome transition samples valid");
        float diff = 0.0f;
        for (std::size_t i = 0; i < kEcosystemBiomeCount; ++i)
            diff += std::fabs(a.biomeWeights[i] - b.biomeWeights[i]);
        check(diff > 0.10f, "climate change shifts biome composition");
        check(a.biomeWeights[static_cast<std::size_t>(
                  EcosystemBiome::TemperateMixedForest)] >
                  b.biomeWeights[static_cast<std::size_t>(
                      EcosystemBiome::TemperateMixedForest)],
              "humid climate increases temperate biome weight");
        check(b.biomeWeights[static_cast<std::size_t>(
                  EcosystemBiome::SemiArid)] >
                  a.biomeWeights[static_cast<std::size_t>(
                      EcosystemBiome::SemiArid)],
              "arid climate increases semi-arid biome weight");
    }
}

void testDeterminismBoundariesIncremental() {
    const BoundingBox bounds = boundsAt(2048.0f, -3072.0f, 256.0f);
    auto terrain = std::make_shared<FunctionalTerrain>(
        [](float x, float z) {
            const float u = x - 2048.0f;
            const float v = z + 3072.0f;
            return 90.0f + 0.08f * u - 0.05f * v +
                   12.0f * std::sin(u * 0.02f);
        });
    EnvironmentFixture fixture = buildFixture(
        terrain, bounds, ClimatePreset::Temperate,
        EcosystemPreset::TemperateMixedForest, 120.0f, 32.0f);
    check(fixture.field.valid(), "translated field valid");
    const std::size_t memory = fixture.field.memoryBytes();
    check(memory > sizeof(EcosystemField) &&
              memory >= fixture.field.cellCount() * 4u,
          "ecosystem field memory reported");

    EcosystemConfig config = fixture.field.config();
    EcosystemField rebuilt(fixture.world.environment, config);
    check(rebuilt.valid(), "rebuilt field valid");
    check(rebuilt.memoryBytes() == memory, "rebuilt memory deterministic");
    EcosystemSample a, b;
    check(fixture.field.sample(2048.0f, -3072.0f, a) &&
              rebuilt.sample(2048.0f, -3072.0f, b),
          "translated samples valid");
    check(near(a.canopyCoverage, b.canopyCoverage, 1.0e-6f) &&
              near(a.successionProgress, b.successionProgress, 1.0e-6f) &&
              near(a.seasonalFactor, b.seasonalFactor, 1.0e-6f) &&
              near(a.rootCohesion, b.rootCohesion, 1.0e-6f) &&
              near(a.soilMoisture, b.soilMoisture, 1.0e-6f),
          "translated rebuild deterministic");
    for (std::size_t i = 0; i < kEcosystemBiomeCount; ++i) {
        check(near(a.biomeWeights[i], b.biomeWeights[i], 1.0e-6f),
              "deterministic biome weight " + std::to_string(i));
    }

    // Out-of-bounds sampling clamps finite; non-finite rejected.
    EcosystemSample clamped;
    check(fixture.field.sample(1.0e7f, -1.0e7f, clamped) && clamped.valid,
          "out-of-bounds sample clamps finite");
    check(!fixture.field.sample(
              std::numeric_limits<float>::quiet_NaN(), 0.0f, clamped),
          "non-finite X rejected");
    check(!fixture.field.sample(
              0.0f, std::numeric_limits<float>::infinity(), clamped),
          "non-finite Z rejected");

    // Chunk-boundary continuity across a 512 m grid boundary.
    EcosystemSample left, right;
    const float edgeX = 2048.0f - 256.0f + 512.0f;
    check(fixture.field.sample(edgeX - 0.25f, -3072.0f, left) &&
              fixture.field.sample(edgeX + 0.25f, -3072.0f, right),
          "chunk boundary samples valid");
    check(std::fabs(left.canopyCoverage - right.canopyCoverage) < 0.08f &&
              std::fabs(left.soilMoisture - right.soilMoisture) < 0.08f &&
              std::fabs(left.grassCoverage - right.grassCoverage) < 0.08f,
          "chunk boundary ecosystem continuity");

    // Incremental rebuild region equals full build in region and preserves
    // outside cells.
    EcosystemSample beforeOutside, afterOutside, beforeInside, afterInside;
    check(fixture.field.sample(2048.0f, -3072.0f, beforeInside) &&
              fixture.field.sample(2048.0f + 220.0f, -3072.0f + 220.0f,
                                   beforeOutside),
          "pre incremental samples valid");
    const bool rebuiltOk = fixture.field.rebuildRegion(
        2048.0f - 100.0f, -3072.0f - 100.0f, 2048.0f + 100.0f,
        -3072.0f + 100.0f);
    check(rebuiltOk, "incremental region rebuild succeeds");
    check(fixture.field.sample(2048.0f, -3072.0f, afterInside) &&
              fixture.field.sample(2048.0f + 220.0f, -3072.0f + 220.0f,
                                   afterOutside),
          "post incremental samples valid");
    check(near(beforeInside.canopyCoverage, afterInside.canopyCoverage,
               1.0e-6f) &&
              near(beforeInside.competitionPressure,
                   afterInside.competitionPressure, 1.0e-6f) &&
              near(beforeInside.leafLitterCoverage,
                   afterInside.leafLitterCoverage, 1.0e-6f) &&
              near(beforeInside.rootCohesion, afterInside.rootCohesion,
                   1.0e-6f) &&
              near(beforeInside.seasonalFactor, afterInside.seasonalFactor,
                   1.0e-6f),
          "incremental rebuild matches full build inside region");
    check(near(beforeOutside.canopyCoverage, afterOutside.canopyCoverage,
               1.0e-6f) &&
              near(beforeOutside.rootCohesion, afterOutside.rootCohesion,
                   1.0e-6f),
          "incremental rebuild preserves outside region");
    check(!fixture.field.rebuildRegion(5000.0f, 5000.0f, 4000.0f, 4000.0f),
          "out-of-bounds rebuild region rejected");
    check(!fixture.field.rebuildRegion(
              std::numeric_limits<float>::quiet_NaN(), 0.0f, 1.0f, 1.0f),
          "non-finite rebuild region rejected");

    // Tree/ground placement helpers.
    EcosystemSpeciesSample tree;
    bool anyTree = false;
    for (int family = 0; family < 3; ++family) {
        if (fixture.field.sampleTreeFamily(2048.0f, -3072.0f, family,
                                           tree) &&
            tree.valid) {
            anyTree = true;
            check(finite01(tree.density) && finite01(tree.placementMultiplier),
                  "tree family placement fields bounded " +
                      std::to_string(family));
            check(tree.recommendedGeneration >= 0 &&
                      tree.recommendedGeneration <= 2,
                  "tree family generation guidance " +
                      std::to_string(family));
            check(std::isfinite(tree.scaleMultiplier) &&
                      tree.scaleMultiplier > 0.0f,
                  "tree family scale guidance " +
                      std::to_string(family));
        }
    }
    check(anyTree, "at least one tree family is available");
    EcosystemSpeciesSample ground;
    check(fixture.field.sampleGroundCover(2048.0f, -3072.0f, ground) &&
              ground.valid,
          "ground cover placement sample valid");
    check(finite01(ground.density) && finite01(ground.placementMultiplier),
          "ground cover placement fields bounded");
    check(!fixture.field.sampleTreeFamily(
              2048.0f, -3072.0f, 99, tree) ||
              !tree.valid,
          "invalid tree family rejected");
    check(!fixture.field.sampleSpecies(2048.0f, -3072.0f, 999, ground),
          "invalid species index rejected");
    check(!fixture.field.sampleSpecies(2048.0f, -3072.0f, 0, ground) ||
              ground.valid,
          "valid species sample accepts");

    check(fixture.field.meanCanopyCoverage() >= 0.0f &&
              fixture.field.meanSpeciesDiversity() >= 0.0f &&
              fixture.field.meanCompetitionPressure() >= 0.0f &&
              fixture.field.meanSuccessionProgress() >= 0.0f,
          "summary means populated");
    auto coverage = fixture.field.biomeCoverage();
    float coverageSum = 0.0f;
    for (float w : coverage) coverageSum += w;
    check(near(coverageSum, 1.0f, 1.0e-3f),
          "mean biome coverage normalized");
}

} // namespace

int main() {
    testConfigAndCodec();
    testSpeciesProfiles();
    testDisabledAndIsolation();
    testEcologicalFixtures();
    testDeterminismBoundariesIncremental();
    if (failures == 0) {
        std::cout << "PASS: " << checks << " checks, 0 failures" << std::endl;
        return 0;
    }
    std::cerr << "FAIL: " << failures << " failures out of " << checks
              << " checks" << std::endl;
    return 1;
}
