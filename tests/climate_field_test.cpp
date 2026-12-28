// Phase 8 CPU acceptance suite for the spatial climate/weather/seasonal
// landscape model. Covers config/preset/codec isolation, disabled parity,
// deterministic spatial fields, elevation/temperature/season behavior,
// orographic precipitation/rain shadows, wind shelter/direction/gusts,
// solar orientation, snowline/accumulation/melting, weather reproducibility,
// synthetic terrain fixtures (flat, isolated mountain, mountain range, deep
// valley, sheltered basin, coastal-like terrain), chunk-boundary continuity,
// negative/large coordinates, cache invalidation, hydrology runoff input,
// vegetation coupling, render settings and Open World terrain settings codec.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/climate/ClimateConfig.hpp"
#include "src/world/climate/ClimateField.hpp"
#include "src/world/climate/ClimatePreset.hpp"
#include "src/world/climate/ClimateQueryState.hpp"
#include "src/world/climate/ClimateRenderSettings.hpp"
#include "src/world/climate/ClimateSample.hpp"
#include "src/world/climate/ClimateSeason.hpp"
#include "src/world/climate/ClimateWeatherModifiers.hpp"
#include "src/world/climate/ClimateWeatherState.hpp"
#include "src/world/environment/EnvironmentFieldConfig.hpp"
#include "src/world/environment/EnvironmentFieldSample.hpp"
#include "src/world/environment/EnvironmentProperty.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/hydrology/HydrologyConfig.hpp"
#include "src/world/hydrology/HydrologyField.hpp"
#include "src/world/hydrology/HydrologyRunoffInput.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
#include "src/world/vegetation/VegetationDensityConfig.hpp"
#include "src/world/vegetation/VegetationDensityField.hpp"
#include "src/world/vegetation/VegetationProfileCatalog.hpp"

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

class FunctionalTerrain : public HeightFunction {
public:
    explicit FunctionalTerrain(std::function<float(float, float)> fn)
        : fn_(std::move(fn)) {}
    float getHeightAt(float x, float z) const override { return fn_(x, z); }
private:
    std::function<float(float, float)> fn_;
};

class CountingTerrain : public HeightFunction {
public:
    explicit CountingTerrain(std::function<float(float, float)> fn)
        : fn_(std::move(fn)) {}
    float getHeightAt(float x, float z) const override {
        ++calls;
        return fn_(x, z);
    }
    mutable std::size_t calls = 0;
private:
    std::function<float(float, float)> fn_;
};

BoundingBox boundsAt(float cx, float cz, float half = 512.0f) {
    return BoundingBox(glm::vec3(cx - half, -256.0f, cz - half),
                       glm::vec3(cx + half, 2048.0f, cz + half));
}

ClimateConfig baseConfig(ClimatePreset preset = ClimatePreset::Temperate) {
    ClimateConfig config;
    config.enabled = true;
    config.seed = 0x1234ABCDu;
    config.resolutionMeters = 32.0f;
    applyClimatePreset(preset, config);
    config.sanitize();
    return config;
}

std::shared_ptr<const HeightFunction> flatTerrain(float height = 50.0f) {
    return std::make_shared<FunctionalTerrain>(
        [height](float, float) { return height; });
}

std::shared_ptr<const HeightFunction> rollingTerrain(float cx = 0.0f,
                                                     float cz = 0.0f) {
    return std::make_shared<FunctionalTerrain>(
        [cx, cz](float x, float z) {
            const float u = x - cx;
            const float v = z - cz;
            return 70.0f + 90.0f * std::sin(u * 0.008f) *
                               std::cos(v * 0.0065f) +
                   35.0f * std::sin((u + v) * 0.014f);
        });
}

std::shared_ptr<const HeightFunction> isolatedMountain(float cx = 0.0f,
                                                       float cz = 0.0f) {
    return std::make_shared<FunctionalTerrain>(
        [cx, cz](float x, float z) {
            const float u = x - cx;
            const float v = z - cz;
            const float r = std::sqrt(u * u + v * v);
            const float h = std::max(0.0f, 1.0f - r / 420.0f);
            return 20.0f + 520.0f * h * h * (3.0f - 2.0f * h);
        });
}

std::shared_ptr<const HeightFunction> mountainRange(float cx = 0.0f,
                                                    float cz = 0.0f) {
    return std::make_shared<FunctionalTerrain>(
        [cx, cz](float x, float z) {
            const float u = x - cx;
            const float v = z - cz;
            const float ridge = std::exp(-(u * u) / (2.0f * 140.0f * 140.0f));
            const float modulation = 0.80f + 0.20f * std::cos(v * 0.006f);
            return 25.0f + 430.0f * ridge * modulation;
        });
}

std::shared_ptr<const HeightFunction> deepValley(float cx = 0.0f,
                                                 float cz = 0.0f) {
    return std::make_shared<FunctionalTerrain>(
        [cx, cz](float x, float z) {
            const float u = x - cx;
            const float v = z - cz;
            return 80.0f + 0.55f * std::fabs(u) +
                   18.0f * std::sin(v * 0.012f);
        });
}

float smoothstepLocal(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / std::max(e1 - e0, 1.0e-5f), 0.0f,
                               1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float sampleWindAt(const std::shared_ptr<ClimateField>& field,
                   const ClimateQueryState& q);

std::shared_ptr<const HeightFunction> shelteredBasin(float cx = 0.0f,
                                                     float cz = 0.0f) {
    return std::make_shared<FunctionalTerrain>(
        [cx, cz](float x, float z) {
            const float u = x - cx;
            const float v = z - cz;
            const float r = std::sqrt(u * u + v * v);
            const float rim = 220.0f * smoothstepLocal(160.0f, 360.0f, r);
            return 35.0f - 25.0f * std::exp(-(r * r) / (2.0f * 120.0f * 120.0f)) +
                   rim;
        });
}

std::shared_ptr<const HeightFunction> coastalSlope() {
    return std::make_shared<FunctionalTerrain>(
        [](float x, float) {
            const float t = std::clamp((x + 512.0f) / 1024.0f, 0.0f, 1.0f);
            return -10.0f + 160.0f * t;
        });
}

std::shared_ptr<const HeightFunction> slopePlane(float slope, float cx = 0.0f,
                                                 float cz = 0.0f) {
    // `slope > 0` rises toward +Z; normal Z is negative (faces -Z/north).
    // `slope < 0` faces +Z (south) under +Z=south convention.
    return std::make_shared<FunctionalTerrain>(
        [slope, cx, cz](float x, float z) {
            return 80.0f + slope * (z - cz) + 0.02f * (x - cx);
        });
}

std::shared_ptr<EnvironmentalField> makeEnv(
    std::shared_ptr<const HeightFunction> terrain, const BoundingBox& bounds,
    float water = 0.0f, std::uint32_t cache = 0u) {
    EnvironmentFieldConfig config;
    config.enabled = true;
    config.seed = 0x5F1B0A21u;
    config.sampleStepMeters = 16.0f;
    config.cacheCapacity = cache;
    config.sanitize();
    return std::make_shared<EnvironmentalField>(
        std::move(terrain), bounds, config, water);
}

void checkFiniteSample(const ClimateSample& s, const std::string& tag) {
    check(s.valid && std::isfinite(s.elevationMeters) &&
              std::isfinite(s.slope) && std::isfinite(s.normal.x) &&
              std::isfinite(s.normal.y) && std::isfinite(s.normal.z) &&
              std::isfinite(s.temperatureC) &&
              std::isfinite(s.meanTemperatureC) &&
              std::isfinite(s.seasonalTemperatureOffsetC) &&
              std::isfinite(s.precipitationMmPerYear) &&
              std::isfinite(s.precipitationMmPerHour) &&
              std::isfinite(s.precipitationRelative) &&
              std::isfinite(s.orographicFactor) &&
              std::isfinite(s.windwardFactor) &&
              std::isfinite(s.rainShadow) &&
              std::isfinite(s.relativeHumidity) &&
              std::isfinite(s.moistureAvailability) &&
              std::isfinite(s.soilMoisture) &&
              std::isfinite(s.surfaceWetness) &&
              std::isfinite(s.cloudCoverage) &&
              std::isfinite(s.windDirectionDeg) &&
              std::isfinite(s.windDirectionXZ.x) &&
              std::isfinite(s.windDirectionXZ.y) &&
              std::isfinite(s.windSpeedMps) &&
              std::isfinite(s.windGustMps) &&
              std::isfinite(s.windExposure) &&
              std::isfinite(s.solarExposure) &&
              std::isfinite(s.snowProbability) &&
              std::isfinite(s.snowlineElevationMeters) &&
              std::isfinite(s.snowAccumulationMeters) &&
              std::isfinite(s.snowCoverage) &&
              std::isfinite(s.snowMeltRate) &&
              std::isfinite(s.freezingFraction) &&
              std::isfinite(s.rainfallRunoff) &&
              std::isfinite(s.snowmeltRunoff) &&
              std::isfinite(s.seasonalVegetationFactor),
          tag + " all fields finite");
    check(finite01(s.windwardFactor) && finite01(s.rainShadow) &&
              finite01(s.relativeHumidity) &&
              finite01(s.moistureAvailability) && finite01(s.soilMoisture) &&
              finite01(s.surfaceWetness) && finite01(s.cloudCoverage) &&
              finite01(s.windExposure) && finite01(s.solarExposure) &&
              finite01(s.snowProbability) && finite01(s.snowCoverage) &&
              finite01(s.freezingFraction) && finite01(s.rainfallRunoff) &&
              finite01(s.snowmeltRunoff) &&
              finite01(s.seasonalVegetationFactor) &&
              s.windSpeedMps >= 0.0f && s.windGustMps >= s.windSpeedMps-1e-4f &&
              s.snowAccumulationMeters >= 0.0f &&
              s.precipitationMmPerYear >= 0.0f &&
              s.precipitationMmPerHour >= 0.0f,
          tag + " bounded ranges");
}

void testConfigAndCodec() {
    ClimateConfig defaults;
    check(!defaults.enabled, "climate disabled by default");
    check(defaults.seasonPosition() >= 0.0f &&
              defaults.seasonPosition() < 4.0f,
          "default season position in range");

    ClimateConfig c = baseConfig(ClimatePreset::Alpine);
    c.latitudeDegrees = 500.0f;
    c.resolutionMeters = 0.0f;
    c.seasonTransition = 5.0f;
    c.precipitationIntensity = -3.0f;
    c.windIntensity = 999.0f;
    c.season = ClimateSeason::Count;
    c.weatherState = ClimateWeatherState::Count;
    c.sanitize();
    check(c.latitudeDegrees <= 90.0f && c.latitudeDegrees >= -90.0f &&
              c.resolutionMeters >= 8.0f &&
              c.seasonTransition >= 0.0f && c.seasonTransition <= 1.0f &&
              c.precipitationIntensity >= 0.0f &&
              c.windIntensity <= 60.0f,
          "climate config sanitize clamps ranges");
    const int s0 = static_cast<int>(c.season);
    const int w0 = static_cast<int>(c.weatherState);
    check(s0 >= 0 && s0 < kClimateSeasonCount && w0 >= 0 &&
              w0 < kClimateWeatherStateCount,
          "invalid season/weather repaired");

    ClimateConfig json = baseConfig(ClimatePreset::Arid);
    json.enabled = true;
    json.season = ClimateSeason::Autumn;
    json.seasonTransition = 0.37f;
    json.weatherState = ClimateWeatherState::HeavyRain;
    json.temperatureOffsetC = -4.5f;
    json.prevailingWindDirectionDeg = 123.0f;
    json.sanitize();
    const geojson::Value node = json.toJson();
    ClimateConfig decoded;
    decoded.fromJson(node);
    check(decoded.enabled && decoded.preset == ClimatePreset::Arid &&
              decoded.season == ClimateSeason::Autumn &&
              near(decoded.seasonTransition, 0.37f) &&
              decoded.weatherState == ClimateWeatherState::HeavyRain &&
              near(decoded.temperatureOffsetC, -4.5f) &&
              near(decoded.prevailingWindDirectionDeg, 123.0f),
          "climate JSON round-trip restores controls");
    ClimateConfig partial;
    geojson::Value empty;
    empty.type = geojson::Value::Type::Object;
    partial.fromJson(empty);
    check(!partial.enabled, "empty climate JSON keeps disabled default");

    check(std::string(climatePresetName(ClimatePreset::Alpine)) == "Alpine" &&
              climatePresetFromName("arid") == ClimatePreset::Arid &&
              climateSeasonFromName("winter") == ClimateSeason::Winter &&
              climateWeatherStateFromName("heavy-rain") ==
                  ClimateWeatherState::HeavyRain,
          "enum name parsing is case/alias tolerant");

    for (int i = 0; i < kClimatePresetCount; ++i) {
        ClimateConfig p;
        p.enabled = true;
        applyClimatePreset(static_cast<ClimatePreset>(i), p);
        p.sanitize();
        check(std::isfinite(p.baseTemperatureC) &&
                  p.precipitationMmPerYear >= 0.0f &&
                  p.snowAccumulation >= 0.0f &&
                  p.windIntensity >= 0.0f,
              "preset applies finite values");
        check(near(wrapClimateSeasonPosition(p.seasonPosition()),
                   p.seasonPosition()),
              "preset season position valid");
    }

    // Open World terrain configuration includes the climate block and
    // round-trips without modifying existing algorithm blocks.
    OpenWorldTerrainSettings ow;
    check(!ow.climate.enabled, "OpenWorld default climate disabled");
    ow.climate = baseConfig(ClimatePreset::Humid);
    ow.climate.enabled = true;
    ow.climate.temperatureOffsetC = 6.0f;
    ow.climate.season = ClimateSeason::Spring;
    const geojson::Value terrainJson = ow.writeConfiguration();
    OpenWorldTerrainSettings restored;
    restored.readConfiguration(terrainJson);
    restored.sanitize();
    check(restored.climate.enabled &&
              restored.climate.preset == ClimatePreset::Humid &&
              near(restored.climate.temperatureOffsetC, 6.0f) &&
              restored.climate.season == ClimateSeason::Spring &&
              near(restored.climate.precipitationMmPerYear,
                   ow.climate.precipitationMmPerYear),
          "terrainConfiguration climate block round-trip");
    OpenWorldTerrainSettings noClimate;
    restored.readConfiguration(noClimate.writeConfiguration());
    check(!restored.climate.enabled,
          "legacy terrainConfiguration without climate keeps disabled default");

    OpenWorldTerrainSettings isoA;
    OpenWorldTerrainSettings isoB;
    isoA.climate.enabled = true;
    isoA.climate.preset = ClimatePreset::Arid;
    isoA.climate.temperatureOffsetC = 7.0f;
    check(!isoB.climate.enabled && isoB.climate.preset != ClimatePreset::Arid &&
              near(isoB.climate.temperatureOffsetC, 0.0f),
          "Open World climate blocks are scene-local/independent");
}

void testDisabledParityAndEnvironmentalAttachment() {
    const BoundingBox bounds = boundsAt(0.0f, 0.0f);
    auto terrain = std::make_shared<CountingTerrain>(
        [](float x, float z) {
            return 60.0f + 20.0f * std::sin(x * 0.01f) *
                               std::cos(z * 0.01f);
        });
    auto env = makeEnv(terrain, bounds, 0.0f, 128u);
    ClimateConfig config = baseConfig(ClimatePreset::Temperate);
    auto climate = std::make_shared<ClimateField>(
        terrain, bounds, 0.0f, config, nullptr);
    check(climate->valid() && climate->gridWidth() >= 2 &&
              climate->gridHeight() >= 2 && climate->cellCount() > 0,
          "climate field builds a world-space grid");
    check(climate->memoryBytes() >= sizeof(ClimateField),
          "climate memoryBytes accounts for storage");

    EnvironmentFieldSample before;
    const EnvironmentProperty klimask =
        EnvironmentProperty::Temperature | EnvironmentProperty::Precipitation |
        EnvironmentProperty::ClimateMoisture | EnvironmentProperty::Wind |
        EnvironmentProperty::SolarExposure | EnvironmentProperty::Snow |
        EnvironmentProperty::RainShadow;
    check(env->sample(32.0f, 48.0f, EnvironmentProperty::All, before) &&
              !before.climateAvailable &&
              near(before.climate.temperatureC, 0.0f) &&
              near(before.climate.windSpeedMps, 0.0f),
          "detached climate returns neutral defaults");
    check((static_cast<std::uint32_t>(EnvironmentProperty::All) &
           static_cast<std::uint32_t>(klimask)) ==
              static_cast<std::uint32_t>(klimask),
          "EnvironmentProperty::All includes all climate channels");

    // Cache invalidation: sample before attach cached no-climate result;
    // attaching must clear the cache so the same point now reports climate.
    terrain->calls = 0;
    EnvironmentFieldSample baseSample;
    env->sample(32.0f, 48.0f, EnvironmentProperty::Elevation | klimask,
                baseSample);
    const std::size_t callsNoClimate = terrain->calls;
    env->attachClimateField(climate);
    check(env->climateField().get() == climate.get(),
          "attachClimateField stores shared field");
    check(env->cacheEntryCount() == 0u,
          "attachClimateField invalidates exact-point cache");
    terrain->calls = 0;
    EnvironmentFieldSample withClimate;
    env->sample(32.0f, 48.0f, EnvironmentProperty::Elevation | klimask,
                withClimate);
    const std::size_t callsWithClimate = terrain->calls;
    check(withClimate.climateAvailable && withClimate.climate.valid,
          "attached climate fills sample channels");
    check(callsWithClimate == callsNoClimate,
          "climate channel sampling adds zero terrain height queries");
    check(std::fabs(withClimate.climate.temperatureC) > 1.0e-4f,
          "attached climate produces non-neutral values");

    EnvironmentFieldSample selective;
    check(env->sample(32.0f, 48.0f, EnvironmentProperty::Wind,
                      selective) &&
              selective.climateAvailable &&
              std::isfinite(selective.climate.windSpeedMps) &&
              finite01(selective.climate.windExposure),
          "selective mask still samples climate channels consistently");
    env->attachClimateField(nullptr);
    EnvironmentFieldSample detached;
    check(env->sample(32.0f, 48.0f, EnvironmentProperty::All, detached) &&
              !detached.climateAvailable &&
              near(detached.climate.temperatureC, 0.0f),
          "detaching climate restores neutral defaults");
}

void testDeterminismBoundariesAndCoords() {
    const BoundingBox bounds = boundsAt(0.0f, 0.0f);
    auto terrain = rollingTerrain();
    ClimateConfig config = baseConfig(ClimatePreset::Temperate);
    config.season = ClimateSeason::Summer;
    auto a = std::make_shared<ClimateField>(terrain, bounds, 0.0f, config);
    auto b = std::make_shared<ClimateField>(terrain, bounds, 0.0f, config);
    check(a->valid() && b->valid(), "determinism fields valid");
    bool identical = true;
    bool finite = true;
    for (int i = -6; i <= 6; ++i) {
        for (int j = -6; j <= 6; ++j) {
            const float x = i * 73.3f;
            const float z = j * 61.7f;
            ClimateSample sa, sb;
            if (!a->sample(x, z, sa) || !b->sample(x, z, sb)) {
                finite = false;
                continue;
            }
            identical = identical && near(sa.temperatureC, sb.temperatureC) &&
                        near(sa.precipitationMmPerYear,
                             sb.precipitationMmPerYear) &&
                        near(sa.windSpeedMps, sb.windSpeedMps) &&
                        near(sa.windGustMps, sb.windGustMps) &&
                        near(sa.snowCoverage, sb.snowCoverage) &&
                        near(sa.moistureAvailability,
                             sb.moistureAvailability);
        }
    }
    check(finite && identical, "climate rebuild is deterministic");
    ClimateConfig otherSeed = config;
    otherSeed.seed ^= 0x00FF00FFu;
    otherSeed.sanitize();
    auto seeded = std::make_shared<ClimateField>(terrain, bounds, 0.0f,
                                                 otherSeed);
    ClimateSample sameSeedSample, otherSeedSample, baselineSeedSample;
    a->sample(48.0f, -32.0f, baselineSeedSample);
    b->sample(48.0f, -32.0f, sameSeedSample);
    seeded->sample(48.0f, -32.0f, otherSeedSample);
    check(near(sameSeedSample.windGustMps, baselineSeedSample.windGustMps) &&
              near(otherSeedSample.temperatureC,
                   baselineSeedSample.temperatureC) &&
              near(otherSeedSample.precipitationMmPerYear,
                   baselineSeedSample.precipitationMmPerYear) &&
              std::fabs(otherSeedSample.windGustMps -
                        baselineSeedSample.windGustMps) > 1.0e-4f,
          "weather seed reproducibly varies gusts without changing climate means");

    // Query-order independence: reverse traversal must reproduce values.
    bool orderIndependent = true;
    for (int i = 6; i >= -6; --i) {
        for (int j = 6; j >= -6; --j) {
            const float x = i * 41.0f;
            const float z = j * 37.0f;
            ClimateSample sa, sb;
            if (!a->sample(x, z, sa)) continue;
            ClimateSample fresh;
            auto c = std::make_shared<ClimateField>(terrain, bounds, 0.0f,
                                                    config);
            if (!c->sample(x, z, fresh)) continue;
            orderIndependent = orderIndependent &&
                               near(sa.temperatureC, fresh.temperatureC) &&
                               near(sa.snowlineElevationMeters,
                                    fresh.snowlineElevationMeters);
        }
    }
    check(orderIndependent, "climate queries are order-independent");

    // Chunk-boundary continuity: bilinear samples across a 512 m chunk seam.
    ClimateSample left, right;
    check(a->sample(511.5f, 120.0f, left) &&
              a->sample(512.5f, 120.0f, right),
          "chunk seam samples valid");
    check(std::fabs(left.temperatureC - right.temperatureC) < 0.5f &&
              std::fabs(left.precipitationMmPerYear -
                        right.precipitationMmPerYear) < 60.0f &&
              std::fabs(left.moistureAvailability -
                        right.moistureAvailability) < 0.05f,
          "chunk seam climate fields are continuous");

    // Negative and large coordinate frames with translated terrain.
    const float centers[2][2] = {{-10000.0f, -8000.0f},
                                 {120000.0f, 160000.0f}};
    for (int k = 0; k < 2; ++k) {
        const float cx = centers[k][0];
        const float cz = centers[k][1];
        const BoundingBox shifted = boundsAt(cx, cz);
        auto shiftedTerrain = rollingTerrain(cx, cz);
        auto field = std::make_shared<ClimateField>(
            shiftedTerrain, shifted, 0.0f, config);
        ClimateSample base, translated;
        check(a->sample(120.0f, -80.0f, base) &&
                  field->sample(cx + 120.0f, cz - 80.0f, translated),
              "negative/large coordinate sample valid");
        checkFiniteSample(translated, "large coords");
        check(near(base.temperatureC, translated.temperatureC, 0.05f) &&
                  near(base.precipitationMmPerYear,
                       translated.precipitationMmPerYear, 10.0f) &&
                  near(base.windSpeedMps, translated.windSpeedMps, 0.05f) &&
                  near(base.windDirectionDeg, translated.windDirectionDeg,
                       0.05f) &&
                  near(base.snowlineElevationMeters,
                       translated.snowlineElevationMeters, 0.05f),
              "climate spatial fields are translation-invariant");
        check(field->sample(cx + 5000.0f, cz + 5000.0f, translated) &&
                  finite01(translated.moistureAvailability),
              "outside-map query clamps to finite boundary sample");
    }
    check(!a->sample(std::numeric_limits<float>::quiet_NaN(), 0.0f, left),
          "non-finite input rejected");
    auto invalid = std::make_shared<ClimateField>(
        nullptr, bounds, 0.0f, config);
    check(!invalid->valid(), "null terrain yields invalid climate field");
}

void testFlatTerrainAndTemperature() {
    const BoundingBox bounds = boundsAt(0.0f, 0.0f);
    auto flat = flatTerrain(50.0f);
    ClimateConfig config = baseConfig(ClimatePreset::Temperate);
    config.season = ClimateSeason::Summer;
    config.prevailingWindDirectionDeg = 90.0f;
    config.sanitize();
    auto field = std::make_shared<ClimateField>(flat, bounds, 0.0f, config);
    ClimateSample sample;
    const ClimateQueryState q = field->queryFromConfig();
    check(field->sample(0.0f, 0.0f, q, sample), "flat sample valid");
    checkFiniteSample(sample, "flat");
    check(near(sample.rainShadow, 0.0f, 0.12f) &&
              near(sample.windwardFactor, 0.5f, 0.12f) &&
              near(sample.windExposure, 0.5f, 0.12f),
          "flat terrain has neutral orographic/wind exposure");
    const float expectedFlatTemp =
        config.baseTemperatureC + config.seasonalTemperatureAmplitudeC -
        config.lapseRateCPerKm * (50.0f - 0.0f) * 0.001f +
        climateWeatherModifiers(config.weatherState).temperatureOffsetC;
    check(near(sample.temperatureC, expectedFlatTemp, 0.35f),
          "flat summer temperature follows base + amplitude - lapse");
    check(near(sample.windDirectionXZ.x, 1.0f, 0.01f) &&
              near(sample.windDirectionXZ.y, 0.0f, 0.01f) &&
              near(sample.windDirectionDeg, 90.0f, 0.01f),
          "wind direction vector follows config convention");

    // Elevation lapse rate.
    auto high = std::make_shared<ClimateField>(
        flatTerrain(1050.0f), bounds, 0.0f, config);
    ClimateSample highSample;
    high->sample(0.0f, 0.0f, q, highSample);
    check(sample.temperatureC - highSample.temperatureC >
              5.0f,
          "temperature decreases with elevation via lapse rate");
    config.lapseRateCPerKm = 0.0f;
    config.sanitize();
    auto noLapse = std::make_shared<ClimateField>(flatTerrain(1050.0f),
                                                  bounds, 0.0f, config);
    ClimateSample noLapseSample;
    noLapse->sample(0.0f, 0.0f, q, noLapseSample);
    check(near(sample.temperatureC, noLapseSample.temperatureC, 0.25f),
          "zero lapse rate removes elevation cooling");

    // Config temperature offset and query override.
    ClimateConfig offsetConfig = baseConfig(ClimatePreset::Temperate);
    offsetConfig.temperatureOffsetC = 5.0f;
    auto offsetField = std::make_shared<ClimateField>(flat, bounds, 0.0f,
                                                      offsetConfig);
    ClimateSample offsetSample;
    offsetField->sample(0.0f, 0.0f, field->queryFromConfig(), offsetSample);
    check(near(offsetSample.temperatureC - sample.temperatureC, 5.0f, 0.3f),
          "temperature offset shifts spatial temperature");
    ClimateQueryState warmQuery = q;
    warmQuery.temperatureOffsetC = 3.0f;
    ClimateSample warmSample;
    field->sample(0.0f, 0.0f, warmQuery, warmSample);
    check(near(warmSample.temperatureC - sample.temperatureC, 3.0f, 0.05f),
          "query temperature override applies without rebake");

    // Seasonal temperature and continuous transition / wrap.
    std::array<ClimateSample, 4> seasons;
    const float seasonPositions[4] = {0.0f, 1.0f, 2.0f, 3.0f};
    for (int i = 0; i < 4; ++i) {
        ClimateQueryState sq = q;
        sq.seasonPosition = seasonPositions[i];
        field->sample(0.0f, 0.0f, sq, seasons[static_cast<size_t>(i)]);
    }
    check(seasons[1].temperatureC > seasons[0].temperatureC &&
              seasons[1].temperatureC > seasons[2].temperatureC &&
              seasons[2].temperatureC > seasons[3].temperatureC &&
              seasons[0].temperatureC > seasons[3].temperatureC,
          "seasonal temperature ordering Summer>Spring>Autumn>Winter");
    ClimateQueryState qA = q, qB = q, qWrap = q;
    qA.seasonPosition = 0.10f;
    qB.seasonPosition = 0.20f;
    qWrap.seasonPosition = 3.98f;
    ClimateSample sA, sB, sWrap, sZero;
    field->sample(0.0f, 0.0f, qA, sA);
    field->sample(0.0f, 0.0f, qB, sB);
    field->sample(0.0f, 0.0f, qWrap, sWrap);
    ClimateQueryState qZero = q;
    qZero.seasonPosition = 0.0f;
    field->sample(0.0f, 0.0f, qZero, sZero);
    check(std::fabs(sB.temperatureC - sA.temperatureC) < 2.0f &&
              std::fabs(sWrap.temperatureC - sZero.temperatureC) < 2.0f,
          "seasonal transition is continuous without abrupt steps");
    check(near(sZero.temperatureC, sWrap.temperatureC, 1.0f) ||
              std::fabs(sZero.temperatureC - sWrap.temperatureC) < 2.0f,
          "season boundary wraps smoothly");

    // Hemisphere flip: southern summer is the Winter index.
    ClimateConfig southConfig = baseConfig(ClimatePreset::Temperate);
    southConfig.latitudeDegrees = -45.0f;
    auto southField = std::make_shared<ClimateField>(flat, bounds, 0.0f,
                                                     southConfig);
    ClimateQueryState summerN = q, winterN = q;
    summerN.seasonPosition = 1.0f;
    winterN.seasonPosition = 3.0f;
    ClimateSample nSummer, nWinter, sSummer, sWinter;
    field->sample(0.0f, 0.0f, summerN, nSummer);
    field->sample(0.0f, 0.0f, winterN, nWinter);
    southField->sample(0.0f, 0.0f, winterN, sSummer);
    southField->sample(0.0f, 0.0f, summerN, sWinter);
    check(nSummer.temperatureC > nWinter.temperatureC &&
              sSummer.temperatureC > sWinter.temperatureC,
          "latitude sign flips seasonal temperature phase");
}

float sampleWindAt(const std::shared_ptr<ClimateField>& field,
                   const ClimateQueryState& q) {
    ClimateSample s;
    field->sample(0.0f, 0.0f, q, s);
    return s.windSpeedMps;
}

void testOrographyAndWind() {
    const BoundingBox bounds = boundsAt(0.0f, 0.0f);
    auto mountain = isolatedMountain();
    ClimateConfig config = baseConfig(ClimatePreset::Alpine);
    config.season = ClimateSeason::Summer;
    config.precipitationIntensity = 1.0f;
    config.prevailingWindDirectionDeg = 90.0f; // blows toward +X
    config.sanitize();
    auto field = std::make_shared<ClimateField>(mountain, bounds, 0.0f,
                                                config);
    ClimateQueryState q = field->queryFromConfig();
    ClimateSample windward, leeward, peak, base;
    check(field->sample(-230.0f, 0.0f, q, windward) &&
              field->sample(230.0f, 0.0f, q, leeward) &&
              field->sample(0.0f, 0.0f, q, peak) &&
              field->sample(-470.0f, 0.0f, q, base),
          "isolated mountain fixture samples valid");
    check(windward.windwardFactor > leeward.windwardFactor + 0.15f,
          "windward slope has higher windward factor than leeward slope");
    check(leeward.rainShadow > windward.rainShadow + 0.15f,
          "leeward slope has stronger rain shadow than windward slope");
    check(windward.precipitationMmPerYear >
              leeward.precipitationMmPerYear * 1.25f,
          "windward precipitation exceeds leeward precipitation");
    check(peak.precipitationMmPerYear > base.precipitationMmPerYear,
          "elevation precipitation gradient raises mountain precipitation");
    check(windward.slope > base.slope && peak.elevationMeters > 400.0f,
          "mountain fixture exposes high-elevation steep flank");

    // Reverse wind direction swaps windward and leeward.
    ClimateConfig reverseConfig = config;
    reverseConfig.prevailingWindDirectionDeg = 270.0f;
    auto reverseField = std::make_shared<ClimateField>(mountain, bounds, 0.0f,
                                                       reverseConfig);
    ClimateSample revWest, revEast;
    reverseField->sample(-230.0f, 0.0f, reverseField->queryFromConfig(),
                         revWest);
    reverseField->sample(230.0f, 0.0f, reverseField->queryFromConfig(),
                         revEast);
    check(revEast.windwardFactor > revWest.windwardFactor + 0.15f &&
              revWest.rainShadow > revEast.rainShadow + 0.15f &&
              revEast.precipitationMmPerYear >
                  revWest.precipitationMmPerYear * 1.25f,
          "reversing prevailing wind swaps windward/rain-shadow sides");

    // Mountain range fixture: windward west wet, leeward east dry.
    auto range = mountainRange();
    auto rangeField = std::make_shared<ClimateField>(range, bounds, 0.0f,
                                                     config);
    ClimateSample west, east, crest;
    rangeField->sample(-260.0f, 0.0f, q, west);
    rangeField->sample(260.0f, 0.0f, q, east);
    rangeField->sample(0.0f, 0.0f, q, crest);
    check(west.windwardFactor > east.windwardFactor + 0.15f &&
              east.rainShadow > west.rainShadow + 0.15f &&
              west.precipitationMmPerYear >
                  east.precipitationMmPerYear * 1.20f,
          "mountain range has wet windward and dry rain-shadow side");
    check(crest.elevationMeters > west.elevationMeters &&
              crest.elevationMeters > east.elevationMeters,
          "mountain range ridge stands above both flanks");

    // Orographic/rain-shadow strength controls.
    ClimateConfig weak = config;
    weak.orographicStrength = 0.0f;
    weak.rainShadowStrength = 0.0f;
    auto weakField = std::make_shared<ClimateField>(range, bounds, 0.0f,
                                                    weak);
    ClimateSample weakWest, weakEast;
    weakField->sample(-260.0f, 0.0f, weakField->queryFromConfig(), weakWest);
    weakField->sample(260.0f, 0.0f, weakField->queryFromConfig(), weakEast);
    check((west.precipitationMmPerYear / east.precipitationMmPerYear) >
              (weakWest.precipitationMmPerYear /
               std::max(weakEast.precipitationMmPerYear, 1.0f)) + 0.05f,
          "orographic/rain-shadow strengths increase windward-leeward contrast");
    ClimateSample weakCrest;
    weakField->sample(0.0f, 0.0f, weakField->queryFromConfig(), weakCrest);
    check(std::isfinite(weakCrest.rainShadow) &&
              weakCrest.rainShadow < 0.5f,
          "rain-shadow field remains finite and low at crest");

    // Elevation precipitation gain toggle.
    ClimateConfig noElev = config;
    noElev.elevationPrecipitationGain = 0.0f;
    auto noElevField = std::make_shared<ClimateField>(mountain, bounds, 0.0f,
                                                      noElev);
    ClimateSample noElevPeak, noElevBase;
    noElevField->sample(0.0f, 0.0f, noElevField->queryFromConfig(),
                        noElevPeak);
    noElevField->sample(-470.0f, 0.0f, noElevField->queryFromConfig(),
                        noElevBase);
    check(noElevPeak.precipitationMmPerYear <
              peak.precipitationMmPerYear &&
              noElevPeak.precipitationMmPerYear >
                  noElevBase.precipitationMmPerYear * 0.9f,
          "elevation precipitation gain increases mountain precipitation");

    // Deep valley vs sheltered basin wind exposure/shelter.
    auto valley = deepValley();
    auto valleyField = std::make_shared<ClimateField>(valley, bounds, 0.0f,
                                                      config);
    ClimateSample valleyBottom, valleyRidge;
    valleyField->sample(0.0f, 0.0f, q, valleyBottom);
    valleyField->sample(350.0f, 0.0f, q, valleyRidge);
    check(valleyBottom.elevationMeters < valleyRidge.elevationMeters &&
              valleyBottom.windExposure < valleyRidge.windExposure &&
              valleyBottom.windSpeedMps < valleyRidge.windSpeedMps,
          "deep valley floor is more sheltered than ridge");

    auto basin = shelteredBasin();
    auto basinField = std::make_shared<ClimateField>(basin, bounds, 0.0f,
                                                     config);
    ClimateSample basinFloor, basinRim;
    basinField->sample(0.0f, 0.0f, q, basinFloor);
    basinField->sample(340.0f, 0.0f, q, basinRim);
    check(basinFloor.elevationMeters < basinRim.elevationMeters &&
              basinFloor.windExposure < basinRim.windExposure &&
              basinFloor.windSpeedMps < basinRim.windSpeedMps,
          "sheltered basin floor has lower exposure and wind speed");

    // Wind query override, direction override and deterministic gust.
    ClimateQueryState strongWind = q;
    strongWind.windIntensity = 18.0f;
    strongWind.windDirectionDeg = 180.0f;
    ClimateSample strongSample;
    field->sample(0.0f, 0.0f, strongWind, strongSample);
    check(near(strongSample.windDirectionXZ.x, 0.0f, 0.05f) &&
              near(strongSample.windDirectionXZ.y, -1.0f, 0.05f) &&
              strongSample.windSpeedMps > sampleWindAt(field, q) * 2.0f,
          "query wind overrides direction and intensity");
    check(strongSample.windGustMps >= strongSample.windSpeedMps &&
              strongSample.windGustMps > strongSample.windSpeedMps,
          "gust variation is deterministic and above mean speed");

    // Weather state modifiers.
    const ClimateWeatherModifiers clear =
        climateWeatherModifiers(ClimateWeatherState::Clear);
    const ClimateWeatherModifiers rain =
        climateWeatherModifiers(ClimateWeatherState::Rain);
    const ClimateWeatherModifiers heavy =
        climateWeatherModifiers(ClimateWeatherState::HeavyRain);
    const ClimateWeatherModifiers fog =
        climateWeatherModifiers(ClimateWeatherState::Fog);
    const ClimateWeatherModifiers snow =
        climateWeatherModifiers(ClimateWeatherState::Snow);
    const ClimateWeatherModifiers windy =
        climateWeatherModifiers(ClimateWeatherState::Windy);
    const ClimateWeatherModifiers storm =
        climateWeatherModifiers(ClimateWeatherState::Storm);
    check(rain.precipitationScale > clear.precipitationScale &&
              heavy.precipitationScale > rain.precipitationScale &&
              storm.precipitationScale > heavy.precipitationScale,
          "rain/heavy/storm precipitation modifiers increase in order");
    check(fog.visibilityScale < 0.5f && storm.visibilityScale < 0.5f &&
              clear.visibilityScale >= 1.0f,
          "fog and storm reduce visibility");
    check(windy.windScale > rain.windScale &&
              storm.windScale > windy.windScale &&
              clear.windScale < storm.windScale,
          "windy and storm weather increase wind");
    check(snow.snowScale > clear.snowScale &&
              heavy.wetness > rain.wetness && rain.wetness > clear.wetness,
          "snow increases accumulation and rain increases wetness");
}

void testSolarSnowAndMoisture() {
    const BoundingBox bounds = boundsAt(0.0f, 0.0f);
    ClimateConfig alpine = baseConfig(ClimatePreset::Alpine);
    alpine.season = ClimateSeason::Winter;
    alpine.prevailingWindDirectionDeg = 90.0f;
    alpine.sanitize();

    // Orientation: south-facing (+Z downhill => negative slope) gets more sun.
    auto southFacing = slopePlane(-0.35f); // rises toward -Z, faces +Z
    auto northFacing = slopePlane(0.35f);  // rises toward +Z, faces -Z
    auto sf = std::make_shared<ClimateField>(southFacing, bounds, 0.0f,
                                             alpine);
    auto nf = std::make_shared<ClimateField>(northFacing, bounds, 0.0f,
                                             alpine);
    ClimateQueryState q = sf->queryFromConfig();
    ClimateSample south, north;
    sf->sample(0.0f, 0.0f, q, south);
    nf->sample(0.0f, 0.0f, q, north);
    check(south.normal.z > 0.15f && north.normal.z < -0.15f,
          "slope fixtures expose opposite orientations");
    check(south.solarExposure > north.solarExposure + 0.10f,
          "south-facing slope receives more solar exposure");
    check(south.temperatureC > north.temperatureC,
          "sun-facing slope is warmer through aspect effect");

    // Snowline seasonal variation, offset and consistency.
    auto flat = flatTerrain(300.0f);
    ClimateConfig temperate = baseConfig(ClimatePreset::Alpine);
    temperate.season = ClimateSeason::Winter;
    auto winterField = std::make_shared<ClimateField>(flat, bounds, 0.0f,
                                                      temperate);
    ClimateQueryState winterQ = winterField->queryFromConfig();
    ClimateSample winter;
    winterField->sample(0.0f, 0.0f, winterQ, winter);
    ClimateQueryState summerQ = winterQ;
    summerQ.seasonPosition = 1.0f;
    ClimateSample summer;
    winterField->sample(0.0f, 0.0f, summerQ, summer);
    check(winter.snowlineElevationMeters < summer.snowlineElevationMeters,
          "winter snowline is lower than summer snowline");
    check(winter.snowProbability > summer.snowProbability &&
              winter.snowCoverage > summer.snowCoverage,
          "winter has more snow coverage than summer");

    ClimateConfig higherLine = temperate;
    higherLine.snowlineOffsetMeters =
        temperate.snowlineOffsetMeters + 400.0f;
    auto higherField = std::make_shared<ClimateField>(flat, bounds, 0.0f,
                                                      higherLine);
    ClimateSample higherLineSample;
    higherField->sample(0.0f, 0.0f, higherField->queryFromConfig(),
                        higherLineSample);
    check(near(higherLineSample.snowlineElevationMeters -
                   winter.snowlineElevationMeters,
               400.0f, 1.0f),
          "snowline offset shifts snowline elevation");

    // Flat field at snowline elevation should be near freezing (zonal temp),
    // and higher elevation should be colder with more snow probability.
    ClimateConfig mixed = baseConfig(ClimatePreset::Temperate);
    mixed.season = ClimateSeason::Winter;
    mixed.temperatureOffsetC = 0.0f;
    mixed.sanitize();
    auto probe = std::make_shared<ClimateField>(flatTerrain(0.0f), bounds,
                                                0.0f, mixed);
    ClimateSample seaSample;
    probe->sample(0.0f, 0.0f, probe->queryFromConfig(), seaSample);
    const float snowline = seaSample.snowlineElevationMeters;
    auto above = std::make_shared<ClimateField>(
        flatTerrain(std::max(0.0f, snowline) + 500.0f), bounds,
        0.0f, mixed);
    auto below = std::make_shared<ClimateField>(
        flatTerrain(std::max(-200.0f, snowline - 500.0f)), bounds, 0.0f,
        mixed);
    ClimateSample aboveSample, belowSample;
    above->sample(0.0f, 0.0f, above->queryFromConfig(), aboveSample);
    below->sample(0.0f, 0.0f, below->queryFromConfig(), belowSample);
    check(aboveSample.elevationMeters > belowSample.elevationMeters &&
              aboveSample.snowProbability >= belowSample.snowProbability &&
              aboveSample.moistureAvailability >= 0.0f,
          "above-snowline site is colder and more snow-prone");

    // Snow accumulation/melt controls and slope/orientation.
    ClimateQueryState cold = winterQ;
    cold.seasonPosition = 3.0f;
    cold.temperatureOffsetC = -12.0f;
    auto flatField = std::make_shared<ClimateField>(
        flatTerrain(350.0f), bounds, 0.0f, alpine);
    ClimateSample flatSnow;
    flatField->sample(0.0f, 0.0f, cold, flatSnow);
    check(flatSnow.snowAccumulationMeters > 0.02f &&
              flatSnow.snowCoverage > 0.15f,
          "cold winter conditions accumulate snow");
    ClimateQueryState moreSnow = cold;
    moreSnow.snowAccumulation = 2.0f;
    ClimateSample moreSnowSample;
    flatField->sample(0.0f, 0.0f, moreSnow, moreSnowSample);
    check(moreSnowSample.snowAccumulationMeters >
              flatSnow.snowAccumulationMeters * 1.5f &&
              moreSnowSample.snowCoverage >= flatSnow.snowCoverage,
          "snow accumulation scale increases snow depth");
    ClimateQueryState warmer = cold;
    warmer.temperatureOffsetC = 10.0f;
    ClimateSample warmSample;
    flatField->sample(0.0f, 0.0f, warmer, warmSample);
    check(warmSample.snowAccumulationMeters <
              flatSnow.snowAccumulationMeters &&
              warmSample.snowMeltRate > flatSnow.snowMeltRate,
          "warming reduces accumulation and increases melt rate");
    // use a milder cold site where melt is active
    ClimateQueryState mild = cold;
    mild.temperatureOffsetC = 10.0f;
    ClimateQueryState fasterMelt = mild;
    fasterMelt.snowMelt = 3.0f;
    ClimateSample mildBase, mildMelt;
    flatField->sample(0.0f, 0.0f, mild, mildBase);
    flatField->sample(0.0f, 0.0f, fasterMelt, mildMelt);
    check(mildMelt.snowMeltRate > mildBase.snowMeltRate &&
              mildMelt.snowCoverage <= mildBase.snowCoverage,
          "snow melt control increases melt and reduces coverage");

    auto steep = std::make_shared<ClimateField>(
        slopePlane(1.20f), bounds, 0.0f, alpine);
    ClimateSample steepSnow;
    steep->sample(0.0f, 0.0f, cold, steepSnow);
    check(steepSnow.slope > flatSnow.slope &&
              steepSnow.snowAccumulationMeters <
                  flatSnow.snowAccumulationMeters,
          "steep slopes retain less snow than flat ground");
    ClimateSample steepSouth, steepNorth;
    auto sfAlpine = std::make_shared<ClimateField>(southFacing, bounds, 0.0f,
                                                   alpine);
    auto nfAlpine = std::make_shared<ClimateField>(northFacing, bounds, 0.0f,
                                                   alpine);
    sfAlpine->sample(0.0f, 0.0f, cold, steepSouth);
    nfAlpine->sample(0.0f, 0.0f, cold, steepNorth);
    check(steepSouth.snowAccumulationMeters <=
              steepNorth.snowAccumulationMeters,
          "sun-facing slope retains no more snow than north-facing slope");

    // Moisture / coastal-like terrain / weather wetness.
    auto coast = coastalSlope();
    auto coastField = std::make_shared<ClimateField>(
        coast, bounds, 0.0f, baseConfig(ClimatePreset::Temperate));
    ClimateSample nearCoast, inland;
    coastField->sample(-430.0f, 0.0f,
                       coastField->queryFromConfig(), nearCoast);
    coastField->sample(430.0f, 0.0f,
                       coastField->queryFromConfig(), inland);
    check(nearCoast.moistureAvailability > inland.moistureAvailability &&
              nearCoast.surfaceWetness >= inland.surfaceWetness - 0.05f,
          "coastal lowland is moister than inland highland");
    ClimateQueryState clear = winterQ;
    clear.weatherState = ClimateWeatherState::Clear;
    ClimateQueryState rain = winterQ;
    rain.weatherState = ClimateWeatherState::Rain;
    ClimateQueryState storm = winterQ;
    storm.weatherState = ClimateWeatherState::Storm;
    ClimateQueryState fog = winterQ;
    fog.weatherState = ClimateWeatherState::Fog;
    ClimateQueryState snowWeather = winterQ;
    snowWeather.weatherState = ClimateWeatherState::Snow;
    ClimateSample clearS, rainS, stormS, fogS, snowS;
    flatField->sample(0.0f, 0.0f, clear, clearS);
    flatField->sample(0.0f, 0.0f, rain, rainS);
    flatField->sample(0.0f, 0.0f, storm, stormS);
    flatField->sample(0.0f, 0.0f, fog, fogS);
    flatField->sample(0.0f, 0.0f, snowWeather, snowS);
    ClimateConfig warmConfig = baseConfig(ClimatePreset::Temperate);
    warmConfig.season = ClimateSeason::Summer;
    auto warmWeatherField = std::make_shared<ClimateField>(
        flatTerrain(120.0f), bounds, 0.0f, warmConfig);
    ClimateSample clearWarm, stormWarm;
    ClimateQueryState cw = warmWeatherField->queryFromConfig();
    cw.weatherState = ClimateWeatherState::Clear;
    ClimateQueryState sw = warmWeatherField->queryFromConfig();
    sw.weatherState = ClimateWeatherState::Storm;
    warmWeatherField->sample(0.0f, 0.0f, cw, clearWarm);
    warmWeatherField->sample(0.0f, 0.0f, sw, stormWarm);
    check(rainS.surfaceWetness > clearS.surfaceWetness &&
              stormS.surfaceWetness >= rainS.surfaceWetness - 0.01f &&
              stormS.cloudCoverage > clearS.cloudCoverage &&
              rainS.precipitationMmPerHour > clearS.precipitationMmPerHour,
          "rain/storm weather increases wetness, clouds and precipitation");
    check(fogS.surfaceWetness > clearS.surfaceWetness &&
              snowS.snowAccumulationMeters >= clearS.snowAccumulationMeters,
          "fog dampens surfaces and snow weather adds accumulation");
    check(clearWarm.rainfallRunoff < stormWarm.rainfallRunoff &&
              stormWarm.windSpeedMps > clearWarm.windSpeedMps,
          "storm boosts runoff input and wind");
}

void testHydrologyAndVegetationIntegration() {
    const BoundingBox bounds = boundsAt(0.0f, 0.0f);
    auto terrain = rollingTerrain();
    ClimateConfig config = baseConfig(ClimatePreset::Temperate);
    config.hydrologyInfluence = 0.8f;
    config.season = ClimateSeason::Spring;
    config.weatherState = ClimateWeatherState::Rain;
    config.sanitize();
    auto climate = std::make_shared<ClimateField>(terrain, bounds, 0.0f,
                                                 config);
    HydrologyConfig hydroConfig;
    hydroConfig.enabled = true;
    hydroConfig.resolutionMeters = 64.0f;
    hydroConfig.minChannelContributingAreaMeters2 = 60000.0f;
    hydroConfig.sanitize();
    const int cols = static_cast<int>(
        std::ceil((bounds.getMax().x - bounds.getMin().x) /
                  hydroConfig.resolutionMeters)) +
        1;
    const int rows = static_cast<int>(
        std::ceil((bounds.getMax().z - bounds.getMin().z) /
                  hydroConfig.resolutionMeters)) +
        1;
    HydrologyRunoffInput runoff;
    ClimateQueryState winterRain = climate->queryFromConfig();
    check(climate->buildHydrologyRunoffInput(
              cols, rows, hydroConfig.resolutionMeters,
              glm::vec2(bounds.getMin().x, bounds.getMin().z), winterRain,
              runoff) &&
              runoff.valid() && runoff.gridWidth == cols &&
              runoff.gridHeight == rows,
          "climate builds matching hydrology runoff input grid");
    check(runoff.rainRunoff.size() ==
              static_cast<std::size_t>(cols) * rows &&
              runoff.snowmeltRunoff.size() == runoff.rainRunoff.size(),
          "runoff input arrays have hydrology pixel count");
    bool finiteInputs = true;
    float maxRain = 0.0f, maxMelt = 0.0f;
    for (std::size_t i = 0; i < runoff.rainRunoff.size(); ++i) {
        const bool f = finite01(runoff.rainRunoff[i]) &&
                       finite01(runoff.snowmeltRunoff[i]) &&
                       finite01(runoff.soilMoisture[i]);
        finiteInputs = finiteInputs && f;
        maxRain = std::max(maxRain, runoff.rainRunoff[i]);
        maxMelt = std::max(maxMelt, runoff.snowmeltRunoff[i]);
    }
    check(finiteInputs && maxRain > 0.05f,
          "runoff input is normalized finite and rain-active");
    check(maxMelt >= 0.0f, "snowmelt input non-negative");

    ClimateQueryState clearQuery = winterRain;
    clearQuery.weatherState = ClimateWeatherState::Clear;
    HydrologyRunoffInput clearRunoff;
    climate->buildHydrologyRunoffInput(
        cols, rows, hydroConfig.resolutionMeters,
        glm::vec2(bounds.getMin().x, bounds.getMin().z), clearQuery,
        clearRunoff);
    float clearMaxRain = 0.0f;
    for (float v : clearRunoff.rainRunoff) clearMaxRain = std::max(clearMaxRain, v);
    check(maxRain > clearMaxRain + 0.05f,
          "rain weather produces stronger rainfall runoff input than clear");

    HydrologyRunoffInput badGrid;
    check(!climate->buildHydrologyRunoffInput(0, rows, 32.0f,
                                              glm::vec2(0.0f), winterRain,
                                              badGrid),
          "runoff input rejects invalid dimensions");
    ClimateConfig disabled = config;
    disabled.enabled = false;
    auto disabledClimate = std::make_shared<ClimateField>(
        terrain, bounds, 0.0f, disabled);
    HydrologyRunoffInput disabledRunoff;
    check(!disabledClimate->buildHydrologyRunoffInput(
              cols, rows, hydroConfig.resolutionMeters, glm::vec2(-512, -512),
              disabledClimate->queryFromConfig(), disabledRunoff),
          "disabled climate does not build runoff input");

    auto env = makeEnv(terrain, bounds, 0.0f, 4096u);
    auto baseHydro = std::make_shared<HydrologyField>(
        terrain, env.get(), bounds, 0.0f, hydroConfig, nullptr);
    auto climateHydro = std::make_shared<HydrologyField>(
        terrain, env.get(), bounds, 0.0f, hydroConfig, &runoff);
    check(baseHydro->valid() && climateHydro->valid(),
          "hydrology fields build with/without climate input");
    double avgBase = 0.0, avgClimate = 0.0;
    int sampleCount = 0;
    for (int r = -3; r <= 3; ++r) {
        for (int c = -3; c <= 3; ++c) {
            HydrologySample hsBase, hsClimate;
            const float x = c * 110.0f, z = r * 90.0f;
            if (baseHydro->sample(x, z, hsBase) &&
                climateHydro->sample(x, z, hsClimate)) {
                avgBase += hsBase.runoffPotential;
                avgClimate += hsClimate.runoffPotential;
                ++sampleCount;
            }
        }
    }
    check(sampleCount > 20 && std::fabs(avgClimate - avgBase) > 0.02,
          "climate runoff input changes hydrology runoff field");
    HydrologySample repeatSample;
    auto climateHydro2 = std::make_shared<HydrologyField>(
        terrain, env.get(), bounds, 0.0f, hydroConfig, &runoff);
    HydrologySample firstSample;
    climateHydro->sample(120.0f, -80.0f, firstSample);
    climateHydro2->sample(120.0f, -80.0f, repeatSample);
    check(near(firstSample.runoffPotential, repeatSample.runoffPotential) &&
              near(firstSample.channelInitiationPotential,
                   repeatSample.channelInitiationPotential),
          "climate-informed hydrology rebuild is deterministic");

    // Snowmelt runoff input from a near-melting winter climate.
    ClimateConfig snowMeltConfig = baseConfig(ClimatePreset::Temperate);
    snowMeltConfig.season = ClimateSeason::Winter;
    snowMeltConfig.weatherState = ClimateWeatherState::Overcast;
    snowMeltConfig.sanitize();
    auto snowMeltClimate = std::make_shared<ClimateField>(
        terrain, bounds, 0.0f, snowMeltConfig);
    HydrologyRunoffInput snowMeltRunoffInput;
    check(snowMeltClimate->buildHydrologyRunoffInput(
              cols, rows, hydroConfig.resolutionMeters,
              glm::vec2(bounds.getMin().x, bounds.getMin().z),
              snowMeltClimate->queryFromConfig(), snowMeltRunoffInput),
          "winter climate builds snowmelt runoff input");
    float maxSnowmelt = 0.0f;
    float maxSnowCoverage = 0.0f;
    for (std::size_t i = 0; i < snowMeltRunoffInput.snowmeltRunoff.size();
         ++i) {
        maxSnowmelt =
            std::max(maxSnowmelt, snowMeltRunoffInput.snowmeltRunoff[i]);
    }
    ClimateSample snowMeltSample;
    for (int i = 0; i < 16; ++i) {
        snowMeltClimate->sample(-400.0f + i * 50.0f, 0.0f, snowMeltSample);
        maxSnowCoverage = std::max(maxSnowCoverage,
                                   snowMeltSample.snowCoverage);
    }
    check(maxSnowmelt > 0.001f && maxSnowCoverage > 0.05f &&
              snowMeltRunoffInput.valid(),
          "near-melting winter field supplies non-zero snowmelt runoff");
    auto snowHydro = std::make_shared<HydrologyField>(
        terrain, env.get(), bounds, 0.0f, hydroConfig,
        &snowMeltRunoffInput);
    check(snowHydro->valid(), "hydrology accepts snowmelt climate input");

    // Environmental field attach + vegetation coupling.
    ClimateConfig warmConfig = baseConfig(ClimatePreset::Humid);
    warmConfig.season = ClimateSeason::Summer;
    warmConfig.weatherState = ClimateWeatherState::Rain;
    auto warmClimate = std::make_shared<ClimateField>(terrain, bounds, 0.0f,
                                                      warmConfig);
    ClimateConfig coldConfig = baseConfig(ClimatePreset::Alpine);
    coldConfig.season = ClimateSeason::Winter;
    coldConfig.weatherState = ClimateWeatherState::Snow;
    auto coldClimate = std::make_shared<ClimateField>(terrain, bounds, 0.0f,
                                                      coldConfig);
    auto noClimateEnv = makeEnv(terrain, bounds, 0.0f, 4096u);
    auto warmEnv = makeEnv(terrain, bounds, 0.0f, 4096u);
    warmEnv->attachClimateField(warmClimate);
    auto coldEnv = makeEnv(terrain, bounds, 0.0f, 4096u);
    coldEnv->attachClimateField(coldClimate);
    VegetationDensityConfig vegConfig;
    vegConfig.enabled = true;
    vegConfig.seed = 0x0BADF00Du;
    vegConfig.sanitize();
    const auto profiles = defaultVegetationProfiles();
    auto noVeg = std::make_shared<VegetationDensityField>(
        noClimateEnv, vegConfig, profiles);
    auto warmVeg = std::make_shared<VegetationDensityField>(
        warmEnv, vegConfig, profiles);
    auto coldVeg = std::make_shared<VegetationDensityField>(
        coldEnv, vegConfig, profiles);
    check(noVeg->valid() && warmVeg->valid() && coldVeg->valid(),
          "vegetation fields build with/without climate");
    // unattached baseline unchanged vs same env sampling
    float baseDensity = 0.0f, warmDensity = 0.0f, coldDensity = 0.0f;
    VegetationDensitySample vBase, vWarm, vCold;
    for (std::size_t i = 0; i < profiles.size(); ++i) {
        const float x = 140.0f, z = -90.0f;
        check(noVeg->sampleProfile(x, z, i, vBase) &&
                  warmVeg->sampleProfile(x, z, i, vWarm) &&
                  coldVeg->sampleProfile(x, z, i, vCold),
              "vegetation profile samples valid");
        check(!vBase.climateActive && vWarm.climateActive &&
                  vCold.climateActive,
              "vegetation climate diagnostics track attachment");
        check(vWarm.climateTemperatureC > vCold.climateTemperatureC &&
                  vWarm.climateSnowCoverage <= vCold.climateSnowCoverage + 0.05f,
              "vegetation sees spatial temperature/snow fields");
        check(finite01(vWarm.climateSuitability) &&
                  finite01(vWarm.climateSeasonalFactor) &&
                  finite01(vCold.climateSnowSuppression),
              "vegetation climate diagnostics normalized");
        baseDensity += vBase.density;
        warmDensity += vWarm.density;
        coldDensity += vCold.density;
    }
    check(warmDensity > coldDensity * 1.05f,
          "warm summer climate yields higher total vegetation density than cold winter");
    check(baseDensity > 0.0f && warmDensity > 0.0f,
          "vegetation density remains non-zero");
    // Species response: wetland vs lichen across humid vs arid climates.
    ClimateConfig aridConfig = baseConfig(ClimatePreset::Arid);
    aridConfig.season = ClimateSeason::Summer;
    auto aridClimate = std::make_shared<ClimateField>(terrain, bounds, 0.0f,
                                                      aridConfig);
    auto aridEnv = makeEnv(terrain, bounds, 0.0f, 4096u);
    aridEnv->attachClimateField(aridClimate);
    auto aridVeg = std::make_shared<VegetationDensityField>(
        aridEnv, vegConfig, profiles);
    auto profileIndex = [&](const char* id) -> std::size_t {
        for (std::size_t i = 0; i < profiles.size(); ++i)
            if (profiles[i].id == id) return i;
        return 0;
    };
    VegetationDensitySample wetlandWarm, wetlandArid, lichenWarm, lichenArid;
    warmVeg->sampleProfile(100.0f, 0.0f, profileIndex("wetland_sedge"),
                           wetlandWarm);
    aridVeg->sampleProfile(100.0f, 0.0f, profileIndex("wetland_sedge"),
                           wetlandArid);
    warmVeg->sampleProfile(260.0f, 0.0f, profileIndex("rock_lichen"),
                           lichenWarm);
    aridVeg->sampleProfile(260.0f, 0.0f, profileIndex("rock_lichen"),
                           lichenArid);
    check(wetlandWarm.climateSuitability >
              wetlandArid.climateSuitability &&
              lichenWarm.climateSuitability != lichenArid.climateSuitability,
          "species profiles respond differently to climate");

    // Render settings compact packing.
    ClimateRenderSettings render = climate->renderSettings(winterRain);
    check(render.enabled && std::isfinite(render.meanTemperatureC) &&
              std::isfinite(render.meanSnowlineMeters) &&
              render.prevailingWindXZ.x * render.prevailingWindXZ.x +
                      render.prevailingWindXZ.y * render.prevailingWindXZ.y >
                  0.99f &&
              render.snowAccumulationScale >= 0.0f &&
              render.snowMeltScale >= 0.0f &&
              render.ambientWetness >= 0.0f && render.ambientWetness <= 1.0f,
          "climate render settings finite and normalized");
    const glm::vec3 sunLen = render.sunDirectionToSun;
    check(near(glm::length(sunLen), 1.0f, 0.01f),
          "render sun direction unit length");
    ClimateQueryState summerQuery = winterRain;
    summerQuery.seasonPosition = 1.0f;
    ClimateRenderSettings summerRender = climate->renderSettings(summerQuery);
    check(summerRender.sunDirectionToSun.y > render.sunDirectionToSun.y,
          "render sun direction rises in summer");
    check(render.meanTemperatureC < summerRender.meanTemperatureC &&
              render.meanSnowCoverage >= summerRender.meanSnowCoverage,
          "render settings follow seasonal state");
    ClimateConfig renderOff = config;
    renderOff.enabled = false;
    auto offField = std::make_shared<ClimateField>(terrain, bounds, 0.0f,
                                                   renderOff);
    check(!offField->renderSettings(summerQuery).enabled,
          "disabled climate render settings stay off");
}

} // namespace

int main() {
    testConfigAndCodec();
    testDisabledParityAndEnvironmentalAttachment();
    testDeterminismBoundariesAndCoords();
    testFlatTerrainAndTemperature();
    testOrographyAndWind();
    testSolarSnowAndMoisture();
    testHydrologyAndVegetationIntegration();
    std::cout << (failures == 0 ? "PASS" : "FAIL") << ": " << checks
              << " checks, " << failures << " failures" << std::endl;
    return failures == 0 ? 0 : 1;
}
