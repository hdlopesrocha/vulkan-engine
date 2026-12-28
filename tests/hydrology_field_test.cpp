// Phase 5 CPU acceptance tests: terrain-aware hydrology over the shared
// EnvironmentalField/terrain systems. Covers configuration/JSON isolation,
// disabled parity, D8/MFD flow routing and accumulation, priority-flood
// depression handling (preserve/fill/raw), deterministic watershed/basin ids,
// synthetic fixtures (inclined plane, radial mountain, ridge-bounded valley,
// closed depression, joining tributaries, flat basin with outlet, multiple
// watersheds), river network extraction/widths/elevation monotonicity,
// lake shorelines/surfaces, moisture/wetland/flood/erosion fields, geological
// influence, negative/large coordinates, determinism/rebuild/cache
// invalidation, EnvironmentalField attachment, road route diagnostics and
// vegetation density integration.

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
#include <type_traits>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/environment/EnvironmentFieldConfig.hpp"
#include "src/world/environment/EnvironmentFieldSample.hpp"
#include "src/world/environment/EnvironmentProperty.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/hydrology/HydrologyField.hpp"
#include "src/world/linear/LinearFeature.hpp"
#include "src/world/linear/LinearFeatureConfig.hpp"
#include "src/world/linear/LinearFeatureControlPoint.hpp"
#include "src/world/linear/LinearFeatureNetwork.hpp"
#include "src/world/linear/LinearRoutePlanner.hpp"
#include "src/world/linear/LinearRouteRequest.hpp"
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

bool finite01(float value) {
    return std::isfinite(value) && value >= -1.0e-5f && value <= 1.0f + 1.0e-5f;
}

class FunctionalTerrain : public HeightFunction {
public:
    explicit FunctionalTerrain(std::function<float(float, float)> fn)
        : fn_(std::move(fn)) {}
    float getHeightAt(float x, float z) const override {
        return fn_(x, z);
    }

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

BoundingBox boundsAt(float centerX, float centerZ, float halfXZ = 512.0f) {
    return BoundingBox(
        glm::vec3(centerX - halfXZ, -128.0f, centerZ - halfXZ),
        glm::vec3(centerX + halfXZ, 1024.0f, centerZ + halfXZ));
}

BoundingBox symmetricBounds(float halfXZ = 512.0f) {
    return boundsAt(0.0f, 0.0f, halfXZ);
}

HydrologyConfig baseConfig(float resolution = 32.0f,
                           float minChannelArea = 20000.0f) {
    HydrologyConfig config;
    config.enabled = true;
    config.resolutionMeters = resolution;
    config.minChannelContributingAreaMeters2 = minChannelArea;
    config.headwaterThreshold = 0.2f;
    config.lakeSensitivity = 0.6f;
    config.wetlandSensitivity = 0.6f;
    config.sanitize();
    return config;
}

EnvironmentFieldConfig envConfig(bool formation = false,
                                 std::uint32_t cache = 0u) {
    EnvironmentFieldConfig config;
    config.enabled = true;
    config.seed = 0x5F1B0A21u;
    config.sampleStepMeters = 16.0f;
    config.cacheCapacity = cache;
    config.formation.enabled = formation;
    if (formation) config.formation.refinementLevel = 1;
    config.sanitize();
    return config;
}

std::shared_ptr<EnvironmentalField> makeEnv(
    std::shared_ptr<const HeightFunction> terrain, const BoundingBox& bounds,
    float waterLevel = 0.0f, bool formation = false,
    std::uint32_t cache = 0u) {
    return std::make_shared<EnvironmentalField>(
        std::move(terrain), bounds, envConfig(formation, cache), waterLevel);
}

void checkFiniteSample(const HydrologySample& sample, const std::string& tag) {
    check(sample.valid && std::isfinite(sample.elevationMeters) &&
              std::isfinite(sample.slope) &&
              std::isfinite(sample.flowAccumulation) &&
              std::isfinite(sample.channelInitiationPotential) &&
              std::isfinite(sample.riverWidthMeters) &&
              std::isfinite(sample.relativeFlowStrength) &&
              std::isfinite(sample.runoffPotential) &&
              std::isfinite(sample.waterDistanceMeters) &&
              std::isfinite(sample.waterProximity) &&
              std::isfinite(sample.hydrologyMoisture) &&
              std::isfinite(sample.wetlandSuitability) &&
              std::isfinite(sample.floodSusceptibility) &&
              std::isfinite(sample.drainageDensity) &&
              std::isfinite(sample.erosionPotential) &&
              std::isfinite(sample.sedimentPotential),
          tag + " sample values finite");
    check(finite01(sample.channelInitiationPotential) &&
              finite01(sample.relativeFlowStrength) &&
              finite01(sample.runoffPotential) &&
              finite01(sample.waterProximity) &&
              finite01(sample.hydrologyMoisture) &&
              finite01(sample.wetlandSuitability) &&
              finite01(sample.floodSusceptibility) &&
              finite01(sample.drainageDensity) &&
              finite01(sample.erosionPotential) &&
              finite01(sample.sedimentPotential),
          tag + " continuous fields in [0,1]");
    check(static_cast<unsigned>(sample.channelClass) <
                  static_cast<unsigned>(HydrologyChannelClass::Count) &&
              static_cast<unsigned>(sample.wetnessClass) <
                  static_cast<unsigned>(HydrologyWetnessClass::Count) &&
              static_cast<unsigned>(sample.flowDirection) <=
                  static_cast<unsigned>(HydrologyFlowDirection::Outlet),
          tag + " enum fields valid");
}

float segDist(float px, float pz, float ax, float az, float bx, float bz) {
    const float vx = bx - ax;
    const float vz = bz - az;
    const float t = std::clamp(
        ((px - ax) * vx + (pz - az) * vz) /
            std::max(vx * vx + vz * vz, 1.0e-6f),
        0.0f, 1.0f);
    const float dx = px - (ax + t * vx);
    const float dz = pz - (az + t * vz);
    return std::sqrt(dx * dx + dz * dz);
}

float valleyHeight(float x, float z) {
    return 180.0f + 0.7f * std::abs(x) - 0.08f * z;
}

float mountainHeight(float x, float z) {
    const float r = std::sqrt(x * x + z * z);
    return 120.0f + 260.0f * std::max(0.0f, 1.0f - r / 450.0f);
}

float bowlHeight(float x, float z) {
    const float r2 = x * x + z * z;
    return 180.0f - 110.0f * std::exp(-r2 / (2.0f * 130.0f * 130.0f));
}

float tributaryHeight(float x, float z) {
    const float base = 220.0f - 0.07f * z;
    const float d1 = segDist(x, z, -360.0f, -420.0f, 0.0f, 0.0f);
    const float d2 = segDist(x, z, 360.0f, -420.0f, 0.0f, 0.0f);
    const float d3 = segDist(x, z, 0.0f, 0.0f, 0.0f, 500.0f);
    const float d = std::min({d1, d2, d3});
    return base - 35.0f * std::exp(-(d * d) / (2.0f * 45.0f * 45.0f));
}

float flatOutletHeight(float x, float z) {
    (void)z;
    return x < 300.0f ? 100.0f : 100.0f - 0.12f * (x - 300.0f);
}

LinearFeatureControlPoint roadPoint(float x, float z) {
    LinearFeatureControlPoint p;
    p.position = glm::vec3(x, 0.0f, z);
    return p;
}

LinearFeature makeRoad(std::uint64_t id, const std::vector<glm::vec2>& points) {
    LinearFeature feature;
    feature.id = id;
    feature.name = "Hydrology Test Road " + std::to_string(id);
    feature.type = LinearFeatureType::SecondaryRoad;
    feature.style = defaultLinearFeatureStyle(LinearFeatureType::SecondaryRoad);
    for (const glm::vec2& p : points)
        feature.controlPoints.push_back(roadPoint(p.x, p.y));
    feature.sanitize();
    return feature;
}

std::shared_ptr<const LinearFeatureNetwork> makeRoadNetwork(
    const std::shared_ptr<const HeightFunction>& terrain,
    const BoundingBox& bounds, float waterLevel,
    const std::vector<glm::vec2>& points) {
    LinearFeatureConfig config;
    config.enabled = true;
    config.terrainModificationEnabled = false;
    config.vegetationClearanceEnabled = false;
    config.features = {makeRoad(5001, points)};
    config.sanitize();
    return LinearFeatureNetwork::build(config, terrain, bounds, waterLevel);
}

} // namespace

int main() {
    static_assert(std::is_trivially_copyable_v<HydrologySample>);
    static_assert(std::is_trivially_copyable_v<EnvironmentFieldSample>);

    // ── 1. Configuration, sanitize, JSON codec and scene-local settings ──
    {
        HydrologyConfig defaults;
        check(!defaults.enabled && defaults.resolutionMeters == 32.0f &&
                  defaults.flowAlgorithm == HydrologyFlowAlgorithm::D8 &&
                  defaults.depressionMode ==
                      HydrologyDepressionMode::PreserveBasins &&
                  defaults.seed == 0x48594452u &&
                  defaults.minChannelContributingAreaMeters2 == 300000.0f &&
                  defaults.riverWidthScale == 1.0f &&
                  defaults.paintRivers && defaults.stampLakes &&
                  defaults.maxRenderedLakes == 24u &&
                  defaults.maxPaintedRiverSegments == 256u,
              "hydrology defaults disabled and stable");

        HydrologyConfig broken;
        broken.enabled = true;
        broken.resolutionMeters = -5.0f;
        broken.flowAlgorithm = static_cast<HydrologyFlowAlgorithm>(99);
        broken.depressionMode = static_cast<HydrologyDepressionMode>(99);
        broken.flowExponent = -1.0f;
        broken.minChannelContributingAreaMeters2 = 1.0f;
        broken.headwaterThreshold = 9.0f;
        broken.riverWidthScale = 0.0f;
        broken.riverWidthGrowth = 99.0f;
        broken.headwaterWidthMeters = 0.0f;
        broken.minRiverWidthMeters = 0.0f;
        broken.maxRiverWidthMeters = 100000.0f;
        broken.confluenceWidening = -2.0f;
        broken.lakeSensitivity = 4.0f;
        broken.wetlandSensitivity = -1.0f;
        broken.moistureInfluenceDistance = 0.0f;
        broken.geologicalInfluenceStrength = 4.0f;
        broken.erosionInfluenceStrength = -3.0f;
        broken.coastalMarginMeters = 999.0f;
        broken.maxRenderedLakes = 9999u;
        broken.maxPaintedRiverSegments = 9999u;
        broken.sanitize();
        check(broken.resolutionMeters == 8.0f &&
                  broken.flowAlgorithm == HydrologyFlowAlgorithm::D8 &&
                  broken.depressionMode ==
                      HydrologyDepressionMode::PreserveBasins &&
                  broken.flowExponent == 1.0f &&
                  broken.minChannelContributingAreaMeters2 == 1000.0f &&
                  near(broken.headwaterThreshold, 1.0f) &&
                  broken.riverWidthScale == 0.05f &&
                  broken.riverWidthGrowth == 2.0f &&
                  broken.headwaterWidthMeters == 0.25f &&
                  broken.minRiverWidthMeters == 0.1f &&
                  broken.maxRiverWidthMeters == 512.0f &&
                  broken.confluenceWidening == 0.0f &&
                  near(broken.lakeSensitivity, 1.0f) &&
                  broken.wetlandSensitivity == 0.0f &&
                  broken.moistureInfluenceDistance == 10.0f &&
                  near(broken.geologicalInfluenceStrength, 1.0f) &&
                  broken.erosionInfluenceStrength == 0.0f &&
                  broken.coastalMarginMeters == 100.0f &&
                  broken.maxRenderedLakes == 512u &&
                  broken.maxPaintedRiverSegments == 2048u,
              "hydrology config sanitize clamps all numeric ranges");

        HydrologyConfig custom = baseConfig(48.0f, 120000.0f);
        custom.seed = 0x1234ABCDu;
        custom.flowAlgorithm = HydrologyFlowAlgorithm::Mfd;
        custom.depressionMode = HydrologyDepressionMode::FillOnly;
        custom.flowExponent = 3.25f;
        custom.headwaterThreshold = 0.42f;
        custom.riverWidthScale = 1.75f;
        custom.riverWidthGrowth = 0.72f;
        custom.headwaterWidthMeters = 6.5f;
        custom.minRiverWidthMeters = 2.5f;
        custom.maxRiverWidthMeters = 64.0f;
        custom.confluenceWidening = 0.4f;
        custom.lakeSensitivity = 0.8f;
        custom.wetlandSensitivity = 0.3f;
        custom.moistureInfluenceDistance = 350.0f;
        custom.geologicalInfluenceStrength = 0.85f;
        custom.erosionInfluenceStrength = 0.35f;
        custom.coastalMarginMeters = 1.25f;
        custom.maxRenderedLakes = 7u;
        custom.maxPaintedRiverSegments = 33u;
        custom.paintRivers = false;
        custom.stampLakes = false;
        custom.sanitize();
        const geojson::Value json = custom.toJson();
        HydrologyConfig decoded;
        decoded.fromJson(json);
        check(decoded.enabled && decoded.seed == custom.seed &&
                  near(decoded.resolutionMeters, custom.resolutionMeters) &&
                  decoded.flowAlgorithm == custom.flowAlgorithm &&
                  decoded.depressionMode == custom.depressionMode &&
                  near(decoded.flowExponent, custom.flowExponent) &&
                  near(decoded.minChannelContributingAreaMeters2,
                       custom.minChannelContributingAreaMeters2) &&
                  near(decoded.headwaterThreshold,
                       custom.headwaterThreshold) &&
                  near(decoded.riverWidthScale, custom.riverWidthScale) &&
                  near(decoded.riverWidthGrowth, custom.riverWidthGrowth) &&
                  near(decoded.headwaterWidthMeters,
                       custom.headwaterWidthMeters) &&
                  near(decoded.minRiverWidthMeters,
                       custom.minRiverWidthMeters) &&
                  near(decoded.maxRiverWidthMeters,
                       custom.maxRiverWidthMeters) &&
                  near(decoded.confluenceWidening,
                       custom.confluenceWidening) &&
                  near(decoded.lakeSensitivity, custom.lakeSensitivity) &&
                  near(decoded.wetlandSensitivity,
                       custom.wetlandSensitivity) &&
                  near(decoded.moistureInfluenceDistance,
                       custom.moistureInfluenceDistance) &&
                  near(decoded.geologicalInfluenceStrength,
                       custom.geologicalInfluenceStrength) &&
                  near(decoded.erosionInfluenceStrength,
                       custom.erosionInfluenceStrength) &&
                  near(decoded.coastalMarginMeters,
                       custom.coastalMarginMeters) &&
                  decoded.maxRenderedLakes == custom.maxRenderedLakes &&
                  decoded.maxPaintedRiverSegments ==
                      custom.maxPaintedRiverSegments &&
                  !decoded.paintRivers && !decoded.stampLakes,
              "hydrology config JSON round-trip preserves all fields");

        geojson::Value legacy;
        legacy.type = geojson::Value::Type::Object;
        HydrologyConfig legacyDecoded = defaults;
        legacyDecoded.fromJson(legacy);
        check(legacyDecoded.enabled == false &&
                  legacyDecoded.resolutionMeters == 32.0f &&
                  legacyDecoded.seed == defaults.seed,
              "empty legacy hydrology JSON keeps defaults");

        OpenWorldTerrainSettings settingsA;
        OpenWorldTerrainSettings settingsB;
        check(!settingsA.hydrology.enabled &&
                  !settingsA.hydrology.paintRivers == false &&
                  settingsA.hydrology.resolutionMeters == 32.0f,
              "OpenWorldTerrainSettings defaults keep hydrology disabled");
        settingsA.hydrology = custom;
        settingsA.hydrology.enabled = true;
        settingsA.sanitize();
        settingsB.sanitize();
        check(settingsA.hydrology.enabled && !settingsB.hydrology.enabled &&
                  settingsB.hydrology.seed == defaults.seed,
              "scene-local hydrology settings stay isolated");
        const geojson::Value terrainJson = settingsA.writeConfiguration();
        check(terrainJson.isObject() && terrainJson.find("hydrology") != nullptr,
              "terrainConfiguration writes hydrology block");
        OpenWorldTerrainSettings reloaded;
        reloaded.readConfiguration(terrainJson);
        check(reloaded.hydrology.enabled &&
                  reloaded.hydrology.seed == custom.seed &&
                  reloaded.hydrology.flowAlgorithm ==
                      HydrologyFlowAlgorithm::Mfd &&
                  reloaded.hydrology.depressionMode ==
                      HydrologyDepressionMode::FillOnly,
              "terrainConfiguration hydrology block reloads");
    }

    // ── 2. Disabled parity and EnvironmentalField integration ────────────
    {
        HydrologyField empty;
        HydrologySample emptySample;
        check(!empty.valid() && !empty.sample(0.0f, 0.0f, emptySample) &&
                  !emptySample.valid && empty.cellCount() == 0u,
              "default hydrology field invalid and rejects sampling");
        check((static_cast<std::uint32_t>(EnvironmentProperty::All) &
               (static_cast<std::uint32_t>(
                    EnvironmentProperty::FlowDirection) |
                static_cast<std::uint32_t>(
                    EnvironmentProperty::FlowAccumulation) |
                static_cast<std::uint32_t>(EnvironmentProperty::Watershed) |
                static_cast<std::uint32_t>(
                    EnvironmentProperty::ChannelPotential) |
                static_cast<std::uint32_t>(
                    EnvironmentProperty::WaterProximity) |
                static_cast<std::uint32_t>(
                    EnvironmentProperty::HydrologyMoisture) |
                static_cast<std::uint32_t>(
                    EnvironmentProperty::FloodWetland) |
                static_cast<std::uint32_t>(
                    EnvironmentProperty::ErosionPotential))) ==
              (static_cast<std::uint32_t>(
                   EnvironmentProperty::FlowDirection) |
               static_cast<std::uint32_t>(
                   EnvironmentProperty::FlowAccumulation) |
               static_cast<std::uint32_t>(EnvironmentProperty::Watershed) |
               static_cast<std::uint32_t>(
                   EnvironmentProperty::ChannelPotential) |
               static_cast<std::uint32_t>(
                   EnvironmentProperty::WaterProximity) |
               static_cast<std::uint32_t>(
                   EnvironmentProperty::HydrologyMoisture) |
               static_cast<std::uint32_t>(
                   EnvironmentProperty::FloodWetland) |
               static_cast<std::uint32_t>(
                   EnvironmentProperty::ErosionPotential)),
              "EnvironmentProperty::All includes all eight hydrology channels");

        const auto counting = std::make_shared<CountingTerrain>(valleyHeight);
        const BoundingBox bounds = symmetricBounds(384.0f);
        const HydrologyConfig config = baseConfig();
        HydrologyField hydro(counting, nullptr, bounds, 0.0f, config);
        check(hydro.valid() && hydro.cellCount() > 0u &&
                  hydro.gridWidth() >= 3 && hydro.gridHeight() >= 3 &&
                  near(hydro.cellStepMeters(), 32.0f) &&
                  hydro.waterLevelMeters() == 0.0f,
              "hydrology field builds over terrain grid");

        auto env = std::make_shared<EnvironmentalField>(
            counting, bounds, envConfig(false, 4096u), 0.0f);
        EnvironmentFieldSample without;
        counting->calls = 0;
        check(env->sample(64.0f, 64.0f, EnvironmentProperty::All, without) &&
                  !without.hydrologyAvailable &&
                  without.properties == EnvironmentProperty::All &&
                  counting->calls <= 9u,
              "environment sample All without hydrology has neutral parity");
        const std::size_t callsWithout = counting->calls;

        env->attachHydrologyField(
            std::make_shared<HydrologyField>(counting, env.get(), bounds,
                                             0.0f, config));
        check(env->hydrologyField() != nullptr && env->cacheEntryCount() == 0u,
              "attachHydrologyField installs field and clears cached samples");
        counting->calls = 0;
        EnvironmentFieldSample with;
        check(env->sample(64.0f, 64.0f, EnvironmentProperty::All, with) &&
                  with.hydrologyAvailable &&
                  with.properties == EnvironmentProperty::All &&
                  counting->calls == callsWithout,
              "hydrology sampling adds zero terrain height queries");
        HydrologySample direct;
        check(env->hydrologyField()->sample(64.0f, 64.0f, direct) &&
                  near(with.hydrology.flowAccumulation,
                       direct.flowAccumulation) &&
                  near(with.hydrology.elevationMeters,
                       direct.elevationMeters) &&
                  near(with.hydrology.wetlandSuitability,
                       direct.wetlandSuitability) &&
                  with.hydrology.watershedId == direct.watershedId,
              "environment sample hydrology matches direct hydrology query");

        EnvironmentFieldSample selective;
        check(env->sample(64.0f, 64.0f,
                          EnvironmentProperty::HydrologyMoisture |
                              EnvironmentProperty::FloodWetland,
                          selective) &&
                  selective.hydrologyAvailable &&
                  near(selective.hydrology.hydrologyMoisture,
                       direct.hydrologyMoisture) &&
                  (static_cast<std::uint32_t>(selective.properties) &
                   static_cast<std::uint32_t>(
                       EnvironmentProperty::HydrologyMoisture |
                       EnvironmentProperty::FloodWetland)) != 0u,
              "selective hydrology properties are served");
        EnvironmentFieldSample elevationOnly;
        check(env->sample(64.0f, 64.0f, EnvironmentProperty::Elevation,
                          elevationOnly) &&
                  !elevationOnly.hydrologyAvailable &&
                  (static_cast<std::uint32_t>(elevationOnly.properties) &
                   static_cast<std::uint32_t>(
                       EnvironmentProperty::Elevation)) != 0u,
              "non-hydrology selective requests skip hydrology");
        EnvironmentFieldSample none;
        counting->calls = 0;
        check(env->sample(64.0f, 64.0f, EnvironmentProperty::None, none) &&
                  none.properties == EnvironmentProperty::None &&
                  !none.hydrologyAvailable && counting->calls == 0u,
              "None property request stays zero-cost and hydrology-free");

        // Cache invalidation when hydrology is detached or replaced.
        check(env->cacheEntryCount() > 0u,
              "environment cache populated before invalidation");
        const HydrologyConfig rawConfig = [&] {
            HydrologyConfig c = config;
            c.depressionMode = HydrologyDepressionMode::RawSinks;
            return c;
        }();
        auto rawHydro = std::make_shared<HydrologyField>(
            counting, env.get(), bounds, 0.0f, rawConfig);
        env->attachHydrologyField(rawHydro);
        check(env->cacheEntryCount() == 0u &&
                  env->hydrologyField().get() == rawHydro.get(),
              "replacing hydrology clears environment cache");
        EnvironmentFieldSample rawSample;
        check(env->sample(64.0f, 64.0f, EnvironmentProperty::All, rawSample) &&
                  rawSample.hydrologyAvailable,
              "replacement hydrology is sampled fresh");
        env->attachHydrologyField(nullptr);
        check(env->cacheEntryCount() == 0u &&
                  env->hydrologyField() == nullptr,
              "detaching hydrology clears cache and pointer");
        EnvironmentFieldSample detached;
        check(env->sample(64.0f, 64.0f, EnvironmentProperty::All, detached) &&
                  !detached.hydrologyAvailable,
              "detached hydrology reverts to neutral parity");
    }

    // ── 3. Inclined plane: D8 flow, accumulation, tracing, watersheds ────
    {
        const auto terrain = std::make_shared<FunctionalTerrain>(
            [](float x, float z) {
                (void)z;
                return 300.0f - 0.15f * x;
            });
        const BoundingBox bounds = symmetricBounds(384.0f);
        const HydrologyConfig config = baseConfig(32.0f, 2000.0f);
        HydrologyField hydro(terrain, nullptr, bounds, 0.0f, config);
        check(hydro.valid(), "inclined plane hydrology valid");
        HydrologySample west, mid, east;
        hydro.sample(-256.0f, 0.0f, west);
        hydro.sample(0.0f, 0.0f, mid);
        hydro.sample(256.0f, 0.0f, east);
        check(west.flowDirection == HydrologyFlowDirection::East &&
                  mid.flowDirection == HydrologyFlowDirection::East &&
                  east.flowDirection == HydrologyFlowDirection::East,
              "inclined plane flows deterministically downhill east");
        check(west.flowAccumulation < mid.flowAccumulation &&
                  mid.flowAccumulation < east.flowAccumulation,
              "inclined plane accumulation increases downstream");
        check(west.flowAccumulation >= 32.0f * 32.0f &&
                  near(mid.slope, 0.15f, 0.02f),
              "inclined plane cell area and slope recorded");
        HydrologySample corner;
        hydro.sample(-384.0f, 0.0f, corner);
        check(corner.flowDirection == HydrologyFlowDirection::Outlet,
              "map boundary cells are outlets");
        std::vector<glm::vec2> downstream;
        bool reachedBoundary = false;
        check(hydro.traceDownstream(-256.0f, 0.0f, 512, downstream,
                                    &reachedBoundary) &&
                  downstream.size() > 2u && reachedBoundary &&
                  downstream.front().x < downstream.back().x &&
                  std::fabs(downstream.back().x - 384.0f) < 40.0f,
              "downstream trace follows plane to map boundary");
        std::vector<glm::vec2> upstreamWest, upstreamEast;
        hydro.traceUpstream(-256.0f, 0.0f, 512, upstreamWest);
        hydro.traceUpstream(256.0f, 0.0f, 512, upstreamEast);
        check(upstreamEast.size() > upstreamWest.size() &&
                  upstreamWest.size() >= 2u,
              "upstream trace grows toward downstream");
        check(!hydro.traceDownstream(0.0f, 0.0f, 0u, downstream) &&
                  !hydro.traceUpstream(0.0f, 0.0f, 0u, upstreamWest),
              "zero-step traces reject safely");
        HydrologySample invalid;
        check(!hydro.sample(std::nanf(""), 0.0f, invalid) &&
                  !hydro.sample(0.0f, std::numeric_limits<float>::infinity(),
                                invalid),
              "non-finite coordinates rejected");

        HydrologyField copy(terrain, nullptr, bounds, 0.0f, config);
        HydrologySample midCopy;
        copy.sample(0.0f, 0.0f, midCopy);
        check(midCopy.watershedId == mid.watershedId &&
                  midCopy.drainageBasinId == mid.drainageBasinId &&
                  near(midCopy.flowAccumulation, mid.flowAccumulation),
              "inclined plane rebuild is deterministic");
        HydrologySample outside;
        check(hydro.sample(5000.0f, -5000.0f, outside) &&
                  outside.valid && outside.watershedId != 0u &&
                  outside.flowDirection == HydrologyFlowDirection::Outlet,
              "outside-map sampling clamps to finite boundary");
    }

    // ── 4. Radial mountain: divergent flow, divide, watershed split ──────
    {
        const auto terrain =
            std::make_shared<FunctionalTerrain>(mountainHeight);
        const BoundingBox bounds = symmetricBounds(512.0f);
        const HydrologyConfig config = baseConfig(32.0f, 20000.0f);
        HydrologyField hydro(terrain, nullptr, bounds, 0.0f, config);
        check(hydro.valid(), "radial mountain hydrology valid");
        struct Probe {
            float x, z;
            glm::vec2 radial;
        };
        const std::array<Probe, 4> probes = {{
            {256.0f, 0.0f, {1.0f, 0.0f}},
            {-256.0f, 0.0f, {-1.0f, 0.0f}},
            {0.0f, 256.0f, {0.0f, 1.0f}},
            {0.0f, -256.0f, {0.0f, -1.0f}},
        }};
        std::set<std::uint32_t> sideWatersheds;
        bool radialOutward = true;
        bool accumulationOutward = true;
        for (const Probe& p : probes) {
            HydrologySample s;
            hydro.sample(p.x, p.z, s);
            checkFiniteSample(s, "radial mountain");
            const glm::ivec2 offset =
                hydrologyFlowDirectionOffset(s.flowDirection);
            const float dot = static_cast<float>(offset.x) * p.radial.x +
                              static_cast<float>(offset.y) * p.radial.y;
            if (!(dot > 0.0f)) radialOutward = false;
            sideWatersheds.insert(s.watershedId);
            HydrologySample inner;
            hydro.sample(0.5f * p.x, 0.5f * p.z, inner);
            if (!(s.flowAccumulation > inner.flowAccumulation) ||
                !(s.elevationMeters < inner.elevationMeters)) {
                accumulationOutward = false;
            }
            std::vector<glm::vec2> path;
            bool boundary = false;
            if (!hydro.traceDownstream(p.x, p.z, 512, path, &boundary) ||
                !boundary) {
                radialOutward = false;
            }
        }
        check(radialOutward && accumulationOutward,
              "radial mountain drains outward with increasing accumulation");
        check(sideWatersheds.size() >= 4u,
              "radial mountain has multiple outlet watersheds");
        HydrologySample peak;
        hydro.sample(0.0f, 0.0f, peak);
        checkFiniteSample(peak, "radial peak");
    }

    // ── 5. Ridge-bounded valley: convergence, watershed divide, channels ─
    const auto valleyTerrain =
        std::make_shared<FunctionalTerrain>(valleyHeight);
    const BoundingBox valleyBounds = symmetricBounds(512.0f);
    const HydrologyConfig valleyConfig = baseConfig(32.0f, 20000.0f);
    HydrologyField valleyHydro(valleyTerrain, nullptr, valleyBounds, 0.0f,
                               valleyConfig);
    {
        check(valleyHydro.valid(), "valley hydrology valid");
        HydrologySample left, center, right;
        valleyHydro.sample(-256.0f, 0.0f, left);
        valleyHydro.sample(0.0f, 0.0f, center);
        valleyHydro.sample(256.0f, 0.0f, right);
        check(left.flowDirection == HydrologyFlowDirection::East &&
                  right.flowDirection == HydrologyFlowDirection::West &&
                  center.flowDirection == HydrologyFlowDirection::South,
              "ridge-bounded valley slopes drain into axial valley");
        check(left.watershedId == right.watershedId &&
                  center.watershedId == left.watershedId &&
                  left.watershedId != 0u,
              "valley slopes drain into one shared watershed");
        const auto ridgeTerrain = std::make_shared<FunctionalTerrain>(
            [](float x, float z) {
                (void)z;
                return 220.0f - 0.45f * std::abs(x);
            });
        HydrologyField ridgeHydro(ridgeTerrain, nullptr, valleyBounds, 0.0f,
                                  valleyConfig);
        HydrologySample ridgeLeft, ridgeRight;
        ridgeHydro.sample(-256.0f, 0.0f, ridgeLeft);
        ridgeHydro.sample(256.0f, 0.0f, ridgeRight);
        check(ridgeLeft.flowDirection == HydrologyFlowDirection::West &&
                  ridgeRight.flowDirection == HydrologyFlowDirection::East &&
                  ridgeLeft.watershedId != ridgeRight.watershedId &&
                  ridgeLeft.watershedId != 0u &&
                  ridgeRight.watershedId != 0u,
              "ridge divide splits outward drainage into separate watersheds");
        check(center.flowAccumulation > left.flowAccumulation * 5.0f &&
                  center.channelMember &&
                  center.channelInitiationPotential > 0.5f,
              "valley axis concentrates accumulation and initiates channel");
        check(center.riverId != 0u &&
                  center.riverId == center.watershedId,
              "channel cell carries watershed-derived river id");
        std::vector<glm::vec2> upstream;
        valleyHydro.traceUpstream(0.0f, 0.0f, 2048, upstream);
        check(upstream.size() >= 4u,
              "valley upstream trace collects contributing cells");
        bool sameWatershed = true;
        for (const glm::vec2& p : upstream) {
            HydrologySample s;
            if (!valleyHydro.sample(p.x, p.y, s) ||
                s.watershedId != center.watershedId) {
                sameWatershed = false;
            }
        }
        check(sameWatershed,
              "upstream dominant-graph cells share valley watershed id");
        HydrologySample farLeft;
        valleyHydro.sample(-400.0f, 300.0f, farLeft);
        check(center.waterProximity > farLeft.waterProximity &&
                  center.waterDistanceMeters < farLeft.waterDistanceMeters &&
                  center.wetlandSuitability > farLeft.wetlandSuitability &&
                  center.floodSusceptibility > farLeft.floodSusceptibility,
              "water proximity/wetland/flood concentrated near channel");
        check(center.wetnessClass == HydrologyWetnessClass::OpenWater &&
                  farLeft.wetnessClass != HydrologyWetnessClass::OpenWater &&
                  near(center.hydrologyMoisture, 1.0f, 1.0e-3f),
              "channel is open water and moisture saturates at water body");
    }

    // ── 6. Closed depression: preserve/fill/raw and explicit lakes ───────
    {
        const auto terrain = std::make_shared<FunctionalTerrain>(bowlHeight);
        const BoundingBox bounds = symmetricBounds(512.0f);
        HydrologyConfig preserve = baseConfig(32.0f, 20000.0f);
        HydrologyConfig fill = preserve;
        fill.depressionMode = HydrologyDepressionMode::FillOnly;
        HydrologyConfig raw = preserve;
        raw.depressionMode = HydrologyDepressionMode::RawSinks;
        HydrologyField fPreserve(terrain, nullptr, bounds, 0.0f, preserve);
        HydrologyField fFill(terrain, nullptr, bounds, 0.0f, fill);
        HydrologyField fRaw(terrain, nullptr, bounds, 0.0f, raw);
        check(fPreserve.valid() && fFill.valid() && fRaw.valid(),
              "closed depression builds in all depression modes");

        check(!fPreserve.lakes().empty() &&
                  fPreserve.lakeCellCount() > 0u,
              "PreserveBasins identifies explicit depression lake");
        const HydrologyLake& lake = fPreserve.lakes().front();
        HydrologySample lakeSample;
        fPreserve.sample(lake.center.x, lake.center.y, lakeSample);
        check(lake.id != 0u && (lake.id & 0x80000000u) != 0u &&
                  lake.watershedId != 0u &&
                  lake.areaSquareMeters > 0.0f &&
                  lake.volumeCubicMeters > 0.0f &&
                  lake.maxDepthMeters > 1.0f &&
                  lake.spillElevation > lake.minBedElevation &&
                  lake.waterSurfaceElevation <= lake.spillElevation + 1.0e-4f &&
                  lake.waterSurfaceElevation > lake.minBedElevation &&
                  lakeSample.lake && lakeSample.lakeId == lake.id &&
                  lakeSample.wetnessClass == HydrologyWetnessClass::OpenWater,
              "lake geometry, surface, volume and cell ownership coherent");
        check(lake.shoreline.size() >= 4u &&
                  lake.shoreline.front() != lake.shoreline.back(),
              "lake shoreline is non-degenerate ring without duplicate end");
        bool shorelineFinite = true;
        bool shorelineDistinct = true;
        for (std::size_t i = 0; i < lake.shoreline.size(); ++i) {
            const glm::vec2& p = lake.shoreline[i];
            const glm::vec2& q =
                lake.shoreline[(i + 1) % lake.shoreline.size()];
            if (!std::isfinite(p.x) || !std::isfinite(p.y))
                shorelineFinite = false;
            if (glm::distance(p, q) < 1.0e-3f) shorelineDistinct = false;
        }
        check(shorelineFinite && shorelineDistinct,
              "lake shoreline points finite and non-repeating");
        check(fPreserve.lakeById(lake.id) == &lake &&
                  fPreserve.lakeById(0xdeadbeefu) == nullptr,
              "lake id lookup resolves explicit lake");
        HydrologySample center;
        fPreserve.sample(0.0f, 0.0f, center);
        check(near(center.elevationMeters, 70.0f, 0.5f),
              "lake preservation never flattens original terrain height");
        check(center.closedBasin && center.lake &&
                  lake.closedBasin &&
                  lake.lakeClass == HydrologyLakeClass::ClosedBasin &&
                  fPreserve.closedBasinCellCount() > 0u,
              "terminal closed depression classified as closed basin");

        check(fFill.lakes().empty() && fFill.lakeCellCount() == 0u &&
                  fFill.closedBasinCellCount() == 0u,
              "FillOnly routes depressions without creating lake bodies");
        HydrologySample fillCenter;
        fFill.sample(0.0f, 0.0f, fillCenter);
        check(near(fillCenter.elevationMeters, 70.0f, 0.5f) &&
                  near(fillCenter.flowAccumulation,
                       center.flowAccumulation, 1.0f),
              "FillOnly keeps original heights and routing accumulation");

        HydrologySample rawCenter;
        fRaw.sample(0.0f, 0.0f, rawCenter);
        check(fRaw.lakes().empty() && rawCenter.flowDirection ==
                                           HydrologyFlowDirection::Outlet &&
                  rawCenter.closedBasin &&
                  fRaw.closedBasinCellCount() > 0u &&
                  rawCenter.flowAccumulation > center.flowAccumulation * 4.0f,
              "RawSinks retains terminal interior sink as closed basin");

        HydrologyConfig lowSens = preserve;
        lowSens.lakeSensitivity = 0.0f;
        HydrologyConfig highSens = preserve;
        highSens.lakeSensitivity = 1.0f;
        HydrologyField fLow(terrain, nullptr, bounds, 0.0f, lowSens);
        HydrologyField fHigh(terrain, nullptr, bounds, 0.0f, highSens);
        check(!fLow.lakes().empty() && !fHigh.lakes().empty() &&
                  fHigh.lakes().front().areaSquareMeters >=
                      fLow.lakes().front().areaSquareMeters &&
                  fHigh.lakeCellCount() >= fLow.lakeCellCount(),
              "lake sensitivity raises detected lake extent");
    }

    // ── 7. Two tributaries joining: continuous connected network ─────────
    {
        const auto terrain =
            std::make_shared<FunctionalTerrain>(tributaryHeight);
        const BoundingBox bounds = symmetricBounds(512.0f);
        const HydrologyConfig config = baseConfig(32.0f, 20000.0f);
        HydrologyField hydro(terrain, nullptr, bounds, 0.0f, config);
        check(hydro.valid() && hydro.channelCellCount() > 0u &&
                  !hydro.rivers().empty(),
              "tributary valley produces channels and network segments");
        bool monotonic = true;
        bool widthsValid = true;
        bool pointsFinite = true;
        bool idsUnique = true;
        std::set<std::uint32_t> ids;
        bool confluenceFound = false;
        bool reciprocalLinks = true;
        for (const HydrologyRiverSegment& segment : hydro.rivers()) {
            if (!ids.insert(segment.id).second) idsUnique = false;
            if (segment.id == 0u || segment.riverId == 0u ||
                segment.watershedId == 0u) idsUnique = false;
            if (segment.points.size() < 2u) pointsFinite = false;
            float previous = std::numeric_limits<float>::max();
            for (const HydrologyRiverPoint& point : segment.points) {
                if (!std::isfinite(point.position.x) ||
                    !std::isfinite(point.position.y) ||
                    !std::isfinite(point.elevation) ||
                    !std::isfinite(point.width) ||
                    !std::isfinite(point.flowAccumulation) ||
                    !std::isfinite(point.relativeDischarge) ||
                    !std::isfinite(point.slope)) {
                    pointsFinite = false;
                }
                if (point.elevation > previous + 1.0e-3f) monotonic = false;
                previous = point.elevation;
                if (point.width < config.minRiverWidthMeters - 1.0e-3f ||
                    point.width > config.maxRiverWidthMeters + 1.0e-3f) {
                    widthsValid = false;
                }
            }
            if (segment.minWidthMeters > segment.maxWidthMeters + 1.0e-4f ||
                segment.meanWidthMeters <= 0.0f ||
                segment.strahlerOrder < 1) {
                widthsValid = false;
            }
            check(hydro.riverSegmentById(segment.id) == &segment,
                  "river segment id lookup resolves");
            if (segment.upstreamSegmentIds.size() >= 2u)
                confluenceFound = true;
            for (std::uint32_t downId : segment.downstreamSegmentIds) {
                const HydrologyRiverSegment* down =
                    hydro.riverSegmentById(downId);
                if (!down ||
                    std::find(down->upstreamSegmentIds.begin(),
                              down->upstreamSegmentIds.end(),
                              segment.id) ==
                        down->upstreamSegmentIds.end()) {
                    reciprocalLinks = false;
                }
            }
            for (std::uint32_t upId : segment.upstreamSegmentIds) {
                const HydrologyRiverSegment* up =
                    hydro.riverSegmentById(upId);
                if (!up ||
                    std::find(up->downstreamSegmentIds.begin(),
                              up->downstreamSegmentIds.end(),
                              segment.id) ==
                        up->downstreamSegmentIds.end()) {
                    reciprocalLinks = false;
                }
            }
        }
        if (!(monotonic && pointsFinite)) {
            std::cerr << "  river diagnostics: monotonic=" << monotonic
                      << " finite=" << pointsFinite << " segments="
                      << hydro.rivers().size() << std::endl;
            for (const HydrologyRiverSegment& segment : hydro.rivers()) {
                if (segment.points.size() < 2u) {
                    std::cerr << "    short segment " << segment.id
                              << " pts=" << segment.points.size()
                              << " len=" << segment.lengthMeters << std::endl;
                }
                float prev = std::numeric_limits<float>::max();
                for (const HydrologyRiverPoint& point : segment.points) {
                    if (!std::isfinite(point.position.x) ||
                        !std::isfinite(point.position.y) ||
                        !std::isfinite(point.elevation) ||
                        !std::isfinite(point.width) ||
                        !std::isfinite(point.flowAccumulation) ||
                        !std::isfinite(point.relativeDischarge) ||
                        !std::isfinite(point.slope) ||
                        point.elevation > prev + 1.0e-3f) {
                        std::cerr << "    bad point in seg " << segment.id
                                  << " pos=(" << point.position.x << ","
                                  << point.position.y << ") h="
                                  << point.elevation << " prev=" << prev
                                  << " w=" << point.width << " acc="
                                  << point.flowAccumulation << " dis="
                                  << point.relativeDischarge << " slope="
                                  << point.slope << std::endl;
                        break;
                    }
                    prev = point.elevation;
                }
            }
        }
        check(monotonic && pointsFinite,
              "river centerline points finite and elevations monotonic");
        check(widthsValid && idsUnique,
              "river widths clamped and segment ids unique");
        check(confluenceFound && reciprocalLinks,
              "joining tributaries form confluence with reciprocal links");
        HydrologySample confluence;
        hydro.sample(0.0f, 0.0f, confluence);
        check(confluence.channelMember && confluence.channelSegmentId != 0u &&
                  confluence.receivingRiverId != 0u,
              "confluence cell reports channel segment and receiving river");
        HydrologyField again(terrain, nullptr, bounds, 0.0f, config);
        check(again.rivers().size() == hydro.rivers().size(),
              "river segment count deterministic");
        bool sameSegments = again.rivers().size() == hydro.rivers().size();
        for (std::size_t i = 0; i < hydro.rivers().size() && sameSegments;
             ++i) {
            const HydrologyRiverSegment& a = hydro.rivers()[i];
            const HydrologyRiverSegment& b = again.rivers()[i];
            if (a.id != b.id || a.riverId != b.riverId ||
                a.upstreamSegmentIds != b.upstreamSegmentIds ||
                a.downstreamSegmentIds != b.downstreamSegmentIds ||
                a.points.size() != b.points.size()) {
                sameSegments = false;
                break;
            }
            for (std::size_t k = 0; k < a.points.size(); ++k) {
                if (!near(a.points[k].elevation, b.points[k].elevation) ||
                    !near(a.points[k].width, b.points[k].width) ||
                    glm::distance(a.points[k].position,
                                  b.points[k].position) > 1.0e-4f) {
                    sameSegments = false;
                    break;
                }
            }
        }
        check(sameSegments, "river network geometry rebuild is deterministic");
        HydrologySample sampled;
        hydro.sample(0.0f, 0.0f, sampled);
        check(sampled.receivingRiverId != 0u &&
                  sampled.riverId == sampled.watershedId,
              "channel/river connectivity samples expose stable ids");
    }

    // ── 8. Flat basin with outlet: zero-gradient robustness ──────────────
    {
        const auto terrain =
            std::make_shared<FunctionalTerrain>(flatOutletHeight);
        const BoundingBox bounds = symmetricBounds(512.0f);
        const HydrologyConfig config = baseConfig(32.0f, 2000.0f);
        HydrologyField hydro(terrain, nullptr, bounds, 0.0f, config);
        check(hydro.valid() && hydro.lakes().empty() &&
                  hydro.closedBasinCellCount() == 0u,
              "flat basin with outlet has no false lake/closed basin");
        bool interiorRouted = true;
        float maxAccum = 0.0f;
        for (int row = 1; row < hydro.gridHeight() - 1; ++row) {
            for (int col = 1; col < hydro.gridWidth() - 1; ++col) {
                HydrologySample s;
                if (!hydro.sampleCell(
                        static_cast<std::size_t>(row) *
                                static_cast<std::size_t>(hydro.gridWidth()) +
                            static_cast<std::size_t>(col),
                        s)) {
                    interiorRouted = false;
                    continue;
                }
                if (!std::isfinite(s.flowAccumulation) ||
                    s.flowDirection == HydrologyFlowDirection::Outlet) {
                    interiorRouted = false;
                }
                maxAccum = std::max(maxAccum, s.flowAccumulation);
            }
        }
        check(interiorRouted, "priority-flood epsilon routes flat interior");
        HydrologySample west;
        hydro.sample(-256.0f, 0.0f, west);
        check(maxAccum > west.flowAccumulation && hydro.channelCellCount() > 0u,
              "flat basin drains to lower outlet and initiates channel");
        std::vector<glm::vec2> path;
        bool boundary = false;
        check(hydro.traceDownstream(-256.0f, 0.0f, 512, path, &boundary) &&
                  boundary && path.size() >= 2u,
              "flat basin trace reaches outlet boundary");
        HydrologyField again(terrain, nullptr, bounds, 0.0f, config);
        HydrologySample eastA, eastB;
        hydro.sample(384.0f, 0.0f, eastA);
        again.sample(384.0f, 0.0f, eastB);
        check(eastA.flowDirection == eastB.flowDirection &&
                  near(eastA.flowAccumulation, eastB.flowAccumulation) &&
                  eastA.watershedId == eastB.watershedId,
              "flat basin routing deterministic on equal-height cells");
    }

    // ── 9. D8 vs MFD accumulation and shared watershed ids ───────────────
    {
        const auto terrain = std::make_shared<FunctionalTerrain>(
            [](float x, float z) {
                return 180.0f - 0.35f * std::sqrt(x * x + z * z);
            });
        const BoundingBox bounds = symmetricBounds(384.0f);
        HydrologyConfig d8 = baseConfig(32.0f, 2000.0f);
        HydrologyConfig mfd = d8;
        mfd.flowAlgorithm = HydrologyFlowAlgorithm::Mfd;
        mfd.flowExponent = 4.0f;
        HydrologyField fD8(terrain, nullptr, bounds, 0.0f, d8);
        HydrologyField fMfd(terrain, nullptr, bounds, 0.0f, mfd);
        check(fD8.valid() && fMfd.valid(), "D8 and MFD fields build");
        HydrologySample d8Sample, mfdSample;
        fD8.sample(128.0f, 0.0f, d8Sample);
        fMfd.sample(128.0f, 0.0f, mfdSample);
        check(d8Sample.flowDirection == mfdSample.flowDirection &&
                  mfdSample.flowAccumulation < d8Sample.flowAccumulation &&
                  mfdSample.flowAccumulation > 0.0f,
              "MFD splits accumulation while keeping dominant direction");
        check(mfdSample.watershedId == d8Sample.watershedId &&
                  mfdSample.drainageBasinId == d8Sample.drainageBasinId,
              "MFD and D8 share dominant-graph watershed ids");
        double sumD8 = 0.0;
        double sumMfd = 0.0;
        for (std::size_t i = 0; i < fD8.cellCount(); ++i) {
            HydrologySample a, b;
            fD8.sampleCell(i, a);
            fMfd.sampleCell(i, b);
            sumD8 += a.flowAccumulation;
            sumMfd += b.flowAccumulation;
        }
        check(sumD8 > 0.0 && sumMfd > sumD8,
              "MFD distributes contributions across multiple neighbors");
        HydrologyConfig mfdLowExponent = mfd;
        mfdLowExponent.flowExponent = 1.0f;
        HydrologyField fMfdLow(terrain, nullptr, bounds, 0.0f,
                               mfdLowExponent);
        HydrologySample lowSample;
        fMfdLow.sample(128.0f, 0.0f, lowSample);
        check(lowSample.flowAccumulation != mfdSample.flowAccumulation &&
                  lowSample.watershedId == mfdSample.watershedId,
              "MFD exponent changes split weights, not dominant ids");
    }

    // ── 10. Geology, runoff, wetland, flood, erosion and config effects ──
    {
        const auto terrain =
            std::make_shared<FunctionalTerrain>([](float x, float z) {
                return 180.0f + 0.5f * std::abs(x) - 0.08f * z +
                       12.0f * std::sin(x / 90.0f) * std::cos(z / 110.0f);
            });
        const BoundingBox bounds = symmetricBounds(384.0f);
        HydrologyConfig geo0 = baseConfig(32.0f, 20000.0f);
        geo0.geologicalInfluenceStrength = 0.0f;
        HydrologyConfig geo1 = geo0;
        geo1.geologicalInfluenceStrength = 1.0f;
        const auto env = makeEnv(terrain, bounds);
        HydrologyField fGeo0(terrain, env.get(), bounds, 0.0f, geo0);
        HydrologyField fGeo1(terrain, env.get(), bounds, 0.0f, geo1);
        HydrologyField fNoEnv(terrain, nullptr, bounds, 0.0f, geo1);
        float maxRunoffDelta = 0.0f;
        float maxWetlandDelta = 0.0f;
        float maxErosionDelta = 0.0f;
        float maxEnvVsNoEnv = 0.0f;
        for (std::size_t i = 0; i < fGeo0.cellCount(); ++i) {
            HydrologySample a, b, c;
            fGeo0.sampleCell(i, a);
            fGeo1.sampleCell(i, b);
            fNoEnv.sampleCell(i, c);
            maxRunoffDelta = std::max(
                maxRunoffDelta,
                std::fabs(a.runoffPotential - b.runoffPotential));
            maxWetlandDelta = std::max(
                maxWetlandDelta,
                std::fabs(a.wetlandSuitability - b.wetlandSuitability));
            maxErosionDelta = std::max(
                maxErosionDelta,
                std::fabs(a.erosionPotential - b.erosionPotential));
            maxEnvVsNoEnv = std::max(
                maxEnvVsNoEnv,
                std::fabs(b.runoffPotential - c.runoffPotential));
        }
        check(maxRunoffDelta > 0.01f && maxWetlandDelta > 1.0e-4f &&
                  maxErosionDelta > 0.01f,
              "geological influence modulates runoff, wetland and erosion");
        check(maxEnvVsNoEnv > 0.01f,
              "existing environmental geology/soil classes feed drainage");

        HydrologyConfig lowMoisture = geo1;
        lowMoisture.moistureInfluenceDistance = 50.0f;
        HydrologyConfig highMoisture = geo1;
        highMoisture.moistureInfluenceDistance = 500.0f;
        HydrologyField fLowMoisture(terrain, env.get(), bounds, 0.0f,
                                    lowMoisture);
        HydrologyField fHighMoisture(terrain, env.get(), bounds, 0.0f,
                                     highMoisture);
        HydrologySample lowM, highM;
        fLowMoisture.sample(256.0f, 192.0f, lowM);
        fHighMoisture.sample(256.0f, 192.0f, highM);
        check(highM.waterProximity > lowM.waterProximity,
              "moisture influence distance widens water proximity falloff");

        HydrologyConfig lowWetland = geo1;
        lowWetland.wetlandSensitivity = 0.0f;
        HydrologyConfig highWetland = geo1;
        highWetland.wetlandSensitivity = 1.0f;
        HydrologyField fLowWetland(terrain, env.get(), bounds, 0.0f,
                                   lowWetland);
        HydrologyField fHighWetland(terrain, env.get(), bounds, 0.0f,
                                    highWetland);
        float maxLowWet = 0.0f;
        float maxHighWet = 0.0f;
        for (std::size_t i = 0; i < fLowWetland.cellCount(); ++i) {
            HydrologySample a, b;
            fLowWetland.sampleCell(i, a);
            fHighWetland.sampleCell(i, b);
            maxLowWet = std::max(maxLowWet, a.wetlandSuitability);
            maxHighWet = std::max(maxHighWet, b.wetlandSuitability);
        }
        check(maxHighWet > maxLowWet &&
                  maxHighWet <= 1.0f + 1.0e-4f,
              "wetland sensitivity scales continuous suitability");

        HydrologyConfig lowErosion = geo1;
        lowErosion.erosionInfluenceStrength = 0.0f;
        HydrologyConfig highErosion = geo1;
        highErosion.erosionInfluenceStrength = 1.0f;
        HydrologyField fLowErosion(terrain, env.get(), bounds, 0.0f,
                                   lowErosion);
        HydrologyField fHighErosion(terrain, env.get(), bounds, 0.0f,
                                    highErosion);
        float maxLowE = 0.0f, maxHighE = 0.0f;
        for (std::size_t i = 0; i < fLowErosion.cellCount(); ++i) {
            HydrologySample a, b;
            fLowErosion.sampleCell(i, a);
            fHighErosion.sampleCell(i, b);
            maxLowE = std::max(maxLowE, a.erosionPotential);
            maxHighE = std::max(maxHighE, b.erosionPotential);
        }
        check(maxHighE > maxLowE,
              "erosion influence strength scales erosion potential");
    }

    // ── 11. Width law, channel thresholds and config sensitivity ─────────
    {
        const auto terrain =
            std::make_shared<FunctionalTerrain>(tributaryHeight);
        const BoundingBox bounds = symmetricBounds(512.0f);
        HydrologyConfig baseline = baseConfig(32.0f, 20000.0f);
        HydrologyConfig clamped = baseline;
        clamped.minRiverWidthMeters = 6.0f;
        clamped.maxRiverWidthMeters = 14.0f;
        HydrologyConfig scaled = baseline;
        scaled.riverWidthScale = 2.0f;
        scaled.minRiverWidthMeters = 1.0f;
        scaled.maxRiverWidthMeters = 200.0f;
        HydrologyConfig wideArea = baseline;
        wideArea.minChannelContributingAreaMeters2 = 200000.0f;
        HydrologyConfig lowHeadwater = baseline;
        lowHeadwater.headwaterThreshold = 0.05f;
        HydrologyConfig highHeadwater = baseline;
        highHeadwater.headwaterThreshold = 0.9f;
        HydrologyField fBase(terrain, nullptr, bounds, 0.0f, baseline);
        HydrologyField fClamp(terrain, nullptr, bounds, 0.0f, clamped);
        HydrologyField fScale(terrain, nullptr, bounds, 0.0f, scaled);
        HydrologyField fWide(terrain, nullptr, bounds, 0.0f, wideArea);
        HydrologyField fLowH(terrain, nullptr, bounds, 0.0f, lowHeadwater);
        HydrologyField fHighH(terrain, nullptr, bounds, 0.0f, highHeadwater);
        bool clampOk = true;
        bool baseFinite = true;
        for (const HydrologyRiverSegment& s : fClamp.rivers()) {
            for (const HydrologyRiverPoint& p : s.points) {
                if (p.width < 6.0f - 1.0e-3f ||
                    p.width > 14.0f + 1.0e-3f) {
                    clampOk = false;
                }
            }
        }
        for (const HydrologyRiverSegment& s : fBase.rivers()) {
            for (const HydrologyRiverPoint& p : s.points) {
                if (!std::isfinite(p.width) || p.width <= 0.0f)
                    baseFinite = false;
            }
        }
        check(clampOk && baseFinite && !fClamp.rivers().empty(),
              "min/max river width clamps centerline widths");
        check(fScale.rivers().size() == fBase.rivers().size() &&
                  fScale.rivers().front().meanWidthMeters >=
                      fBase.rivers().front().meanWidthMeters,
              "river width scale increases widths without changing topology");
        check(fWide.channelCellCount() <= fBase.channelCellCount() &&
                  fWide.rivers().size() <= fBase.rivers().size(),
              "larger minimum channel area removes minor channels");
        check(fLowH.channelCellCount() >= fHighH.channelCellCount(),
              "lower headwater threshold initiates at least as many channels");
        HydrologySample channelSample;
        fBase.sample(0.0f, 0.0f, channelSample);
        if (channelSample.channelMember) {
            check(channelSample.riverWidthMeters >=
                          baseline.minRiverWidthMeters - 1.0e-3f &&
                      channelSample.riverWidthMeters <=
                          baseline.maxRiverWidthMeters + 1.0e-3f,
                  "sampled channel width respects configured clamp");
        }
    }

    // ── 12. Negative/large coordinates, determinism and cache invalidation ─
    {
        const auto makeTerrain = [](float cx, float cz) {
            return std::make_shared<FunctionalTerrain>(
                [cx, cz](float x, float z) {
                    const float lx = x - cx;
                    const float lz = z - cz;
                    return valleyHeight(lx, lz);
                });
        };
        const HydrologyConfig config = baseConfig(32.0f, 20000.0f);
        const std::array<std::pair<float, float>, 3> centers = {{
            {0.0f, 0.0f},
            {-10000.0f, -8000.0f},
            {120000.0f, 160000.0f},
        }};
        HydrologySample first;
        bool translationOk = true;
        bool idsOk = true;
        for (std::size_t i = 0; i < centers.size(); ++i) {
            const float cx = centers[i].first;
            const float cz = centers[i].second;
            const auto terrain = makeTerrain(cx, cz);
            const BoundingBox bounds = boundsAt(cx, cz, 384.0f);
            HydrologyField hydro(terrain, nullptr, bounds, 0.0f, config);
            HydrologySample s;
            if (!hydro.valid() || !hydro.sample(cx, cz, s) ||
                !std::isfinite(s.flowAccumulation) ||
                s.flowDirection != HydrologyFlowDirection::South ||
                s.watershedId == 0u ||
                (!s.riverId && s.channelMember)) {
                idsOk = false;
            }
            if (i == 0) {
                first = s;
            } else if (s.flowDirection != first.flowDirection ||
                       std::fabs(s.flowAccumulation - first.flowAccumulation) >
                           1.0f ||
                       s.slope > first.slope + 0.05f) {
                // Local terrain is identical; only seeded IDs may differ.
                translationOk = false;
            }
            // Determinism under repeated sampling order.
            HydrologySample before, after;
            hydro.sample(cx + 64.0f, cz - 64.0f, before);
            for (int k = 0; k < 8; ++k) {
                HydrologySample scratch;
                hydro.sample(cx + 200.0f - 32.0f * k,
                             cz + 150.0f - 20.0f * k, scratch);
            }
            hydro.sample(cx + 64.0f, cz - 64.0f, after);
            if (before.watershedId != after.watershedId ||
                !near(before.flowAccumulation, after.flowAccumulation) ||
                before.flowDirection != after.flowDirection) {
                translationOk = false;
            }
        }
        check(idsOk, "negative/large coordinates produce valid finite routing");
        check(translationOk,
              "routing is translation-invariant and order-independent");

        HydrologyConfig otherSeed = config;
        otherSeed.seed = config.seed ^ 0x9e3779b9u;
        const auto t0 = makeTerrain(0.0f, 0.0f);
        HydrologyField a(t0, nullptr, symmetricBounds(384.0f), 0.0f, config);
        HydrologyField b(t0, nullptr, symmetricBounds(384.0f), 0.0f,
                         otherSeed);
        HydrologySample aS, bS;
        a.sample(64.0f, 64.0f, aS);
        b.sample(64.0f, 64.0f, bS);
        check(aS.watershedId != bS.watershedId &&
                  near(aS.flowAccumulation, bS.flowAccumulation) &&
                  aS.flowDirection == bS.flowDirection,
              "seed changes stable watershed ids without changing flow");

        // Terrain change + attached hydrology cache invalidation.
        const auto changing = std::make_shared<CountingTerrain>(
            [](float x, float z) {
                return 180.0f + 0.7f * std::abs(x) - 0.08f * z;
            });
        const BoundingBox bounds = symmetricBounds(384.0f);
        HydrologyConfig terrainConfig = config;
        auto env = makeEnv(changing, bounds, 0.0f, false, 2048u);
        auto hydroA = std::make_shared<HydrologyField>(
            changing, env.get(), bounds, 0.0f, terrainConfig);
        env->attachHydrologyField(hydroA);
        EnvironmentFieldSample sampleA;
        env->sample(0.0f, 0.0f, EnvironmentProperty::All, sampleA);
        const float accumA = sampleA.hydrology.flowAccumulation;

        auto changedTerrain = std::make_shared<FunctionalTerrain>(
            [](float x, float z) {
                return 180.0f + 0.7f * std::abs(x) - 0.08f * z +
                       90.0f * std::exp(-(x * x + z * z) /
                                        (2.0f * 120.0f * 120.0f));
            });
        auto hydroB = std::make_shared<HydrologyField>(
            changedTerrain, env.get(), bounds, 0.0f, terrainConfig);
        env->attachHydrologyField(hydroB);
        const bool cacheClearedOnAttach = env->cacheEntryCount() == 0u;
        EnvironmentFieldSample sampleB;
        env->sample(0.0f, 0.0f, EnvironmentProperty::All, sampleB);
        float hydroBAccum = 0.0f;
        HydrologySample directB;
        if (hydroB->sample(0.0f, 0.0f, directB))
            hydroBAccum = directB.flowAccumulation;
        check(sampleB.hydrologyAvailable && cacheClearedOnAttach &&
                  near(sampleB.hydrology.elevationMeters,
                       directB.elevationMeters) &&
                  near(sampleB.hydrology.flowAccumulation, hydroBAccum) &&
                  (sampleB.hydrology.elevationMeters != sampleA.hydrology.elevationMeters ||
                   sampleB.hydrology.flowAccumulation != accumA) &&
                  env->hydrologyField().get() == hydroB.get(),
              "terrain change and rebake replace hydrology and clear cache");
    }

    // ── 13. Road route penalties and crossing/flood/wetland diagnostics ──
    {
        const auto terrain =
            std::make_shared<FunctionalTerrain>(valleyHeight);
        const BoundingBox bounds = symmetricBounds(512.0f);
        const HydrologyConfig config = baseConfig(32.0f, 20000.0f);
        auto env = makeEnv(terrain, bounds, 0.0f, false, 4096u);
        auto hydro = std::make_shared<HydrologyField>(
            terrain, env.get(), bounds, 0.0f, config);
        check(hydro->valid() && hydro->channelCellCount() > 0u,
              "road integration hydrology field valid");

        LinearRouteRequest request;
        request.id = 77;
        request.name = "Hydrology Avoidance Route";
        request.start = glm::vec2(-300.0f, 0.0f);
        request.end = glm::vec2(300.0f, 0.0f);
        request.wetlandWeight = 2.5f;
        request.floodWeight = 1.75f;
        request.waterProximityWeight = 0.9f;
        request.channelCrossingWeight = 1.1f;
        request.sanitize();
        LinearFeatureConfig configWithRequest;
        configWithRequest.enabled = true;
        configWithRequest.routeRequests = {request};
        configWithRequest.sanitize();
        const geojson::Value json = configWithRequest.toJson();
        LinearFeatureConfig decoded;
        decoded.fromJson(json);
        check(decoded.routeRequests.size() == 1u &&
                  near(decoded.routeRequests[0].wetlandWeight, 2.5f) &&
                  near(decoded.routeRequests[0].floodWeight, 1.75f) &&
                  near(decoded.routeRequests[0].waterProximityWeight, 0.9f) &&
                  near(decoded.routeRequests[0].channelCrossingWeight, 1.1f),
              "route request JSON round-trips hydrology weights");

        LinearRouteRequest neutral = request;
        neutral.wetlandWeight = 0.0f;
        neutral.floodWeight = 0.0f;
        neutral.waterProximityWeight = 0.0f;
        neutral.channelCrossingWeight = 0.0f;
        neutral.sanitize();
        HydrologySample wetSample;
        hydro->sample(0.0f, 0.0f, wetSample);
        check(wetSample.channelMember || wetSample.wetlandSuitability > 0.2f,
              "selected road cell is hydrologically wet/channel");
        LinearRouteCellSample noHydroCost, neutralHydro, weightedHydro;
        const bool baselineOk =
            LinearRoutePlanner::evaluateCell(*env, 0.0f, 0.0f, request,
                                             noHydroCost);
        check(baselineOk && !noHydroCost.hydrologyAvailable,
              "road cell without hydrology has zero hydrology diagnostics");
        env->attachHydrologyField(hydro);
        const bool neutralOk =
            LinearRoutePlanner::evaluateCell(*env, 0.0f, 0.0f, neutral,
                                             neutralHydro);
        const bool weightedOk =
            LinearRoutePlanner::evaluateCell(*env, 0.0f, 0.0f, request,
                                             weightedHydro);
        check(neutralOk && weightedOk &&
                  neutralHydro.hydrologyAvailable &&
                  weightedHydro.hydrologyAvailable &&
                  near(neutralHydro.cost, noHydroCost.cost, 1.0e-3f) &&
                  weightedHydro.cost > neutralHydro.cost + 0.05f &&
                  weightedHydro.channelMember == wetSample.channelMember &&
                  near(weightedHydro.wetlandSuitability,
                       wetSample.wetlandSuitability) &&
                  near(weightedHydro.floodSusceptibility,
                       wetSample.floodSusceptibility),
              "hydrology adds wetland/flood/proximity/channel route costs");

        // Direct diagnostics on a crossing road and a wet road section.
        const auto crossingNetwork = makeRoadNetwork(
            terrain, bounds, 0.0f,
            {glm::vec2(-260.0f, 0.0f), glm::vec2(260.0f, 0.0f)});
        const HydrologyRoadImpact crossingImpact =
            hydro->analyzeLinearFeatures(*crossingNetwork);
        check(crossingImpact.totalLengthMeters > 400.0f &&
                  crossingImpact.sampledPoints > 10u &&
                  crossingImpact.channelCrossings >= 1u &&
                  crossingImpact.channelLengthMeters > 0.0f &&
                  crossingImpact.floodProneLengthMeters > 0.0f &&
                  crossingImpact.wetlandLengthMeters >= 0.0f,
              "crossing road analysis reports channel crossing and wet length");
        const auto valleyNetwork = makeRoadNetwork(
            terrain, bounds, 0.0f,
            {glm::vec2(0.0f, -260.0f), glm::vec2(0.0f, 260.0f)});
        const HydrologyRoadImpact valleyImpact =
            hydro->analyzeLinearFeatures(*valleyNetwork);
        check(valleyImpact.channelLengthMeters > 100.0f &&
                  valleyImpact.floodProneLengthMeters > 50.0f &&
                  valleyImpact.wetlandLengthMeters > 50.0f,
              "valley road analysis reports flood/wetland/channel lengths");
    }

    // ── 14. Vegetation density response: wetland boost + channel avoidance ─
    {
        const auto terrain = std::make_shared<FunctionalTerrain>(
            [](float x, float z) {
                return 6.0f + 0.15f * std::abs(x) - 0.012f * z;
            });
        const BoundingBox bounds = symmetricBounds(384.0f);
        const HydrologyConfig config = baseConfig(32.0f, 10000.0f);
        auto env = makeEnv(terrain, bounds, 0.0f, false, 8192u);
        auto hydro = std::make_shared<HydrologyField>(
            terrain, env.get(), bounds, 0.0f, config);
        check(hydro->valid() && hydro->channelCellCount() > 0u,
              "vegetation hydrology field valid");
        VegetationDensityConfig densityConfig;
        densityConfig.enabled = true;
        densityConfig.seed = 0x5EEDBEEFu;
        densityConfig.sanitize();
        auto density = std::make_shared<VegetationDensityField>(
            env, densityConfig, defaultVegetationProfiles());
        const std::size_t wetlandIndex =
            vegetationProfileIndexById("wetland_sedge");
        const std::size_t meadowIndex =
            vegetationProfileIndexById("grass_meadow");
        check(wetlandIndex < density->profileCount() &&
                  meadowIndex < density->profileCount(),
              "riparian/wetland and meadow profiles available");

        HydrologySample hydroWet, hydroDry;
        hydro->sample(0.0f, 0.0f, hydroWet);
        hydro->sample(-320.0f, 240.0f, hydroDry);
        check(hydroWet.channelMember, "vegetation fixture has axial channel");

        VegetationDensitySample baselineWet, baselineDry;
        check(density->sampleProfile(0.0f, 0.0f, wetlandIndex,
                                     baselineWet) &&
                  density->sampleProfile(-320.0f, 240.0f, wetlandIndex,
                                         baselineDry) &&
                  !baselineWet.hydrologyActive &&
                  baselineWet.hydrologyMoisture == 0.0f &&
                  baselineWet.wetlandSuitability == 0.0f &&
                  baselineWet.channelExposure == 0.0f,
              "vegetation without hydrology keeps neutral diagnostics");

        env->attachHydrologyField(hydro);
        VegetationDensitySample wet, dry;
        check(density->sampleProfile(0.0f, 0.0f, wetlandIndex, wet) &&
                  density->sampleProfile(-320.0f, 240.0f, wetlandIndex,
                                         dry),
              "vegetation samples with hydrology attached");
        check(wet.hydrologyActive && dry.hydrologyActive &&
                  near(wet.hydrologyMoisture,
                       hydroWet.hydrologyMoisture) &&
                  near(wet.wetlandSuitability,
                       hydroWet.wetlandSuitability) &&
                  near(wet.floodSusceptibility,
                       hydroWet.floodSusceptibility) &&
                  near(wet.waterDistanceMeters,
                       hydroWet.waterDistanceMeters, 1.0e-2f) &&
                  wet.channelExposure > 0.5f &&
                  dry.channelExposure < 0.5f &&
                  wet.waterProximity >= hydroWet.waterProximity,
              "vegetation samples expose hydrology diagnostics");
        check(wet.intrinsicDensity <=
                  baselineWet.intrinsicDensity * 0.06f + 1.0e-4f,
              "exposed drainage channel suppresses inappropriate vegetation");

        // Find a flat wet bank (not open water) for the wetland affinity
        // response comparison against a dry upland point.
        glm::vec2 wetBank(0.0f, 0.0f);
        float bestWet = -1.0f;
        for (int row = 1; row < hydro->gridHeight() - 1; ++row) {
            for (int col = 1; col < hydro->gridWidth() - 1; ++col) {
                HydrologySample s;
                if (!hydro->sampleCell(
                        static_cast<std::size_t>(row) *
                                static_cast<std::size_t>(hydro->gridWidth()) +
                            static_cast<std::size_t>(col),
                        s) ||
                    s.waterBody)
                    continue;
                if (s.wetlandSuitability > bestWet) {
                    bestWet = s.wetlandSuitability;
                    const glm::vec3 mn = hydro->bounds().getMin();
                    wetBank = glm::vec2(
                        mn.x + static_cast<float>(col) *
                                   hydro->cellStepMeters(),
                        mn.z + static_cast<float>(row) *
                                   hydro->cellStepMeters());
                }
            }
        }
        VegetationDensitySample wetBankSample, dryBankSample;
        density->sampleProfile(wetBank.x, wetBank.y, wetlandIndex,
                               wetBankSample);
        density->sampleProfile(-320.0f, 240.0f, wetlandIndex,
                               dryBankSample);
        if (!(bestWet > 0.15f && wetBankSample.hydrologyActive &&
              wetBankSample.channelExposure < 0.5f &&
              wetBankSample.density > dryBankSample.density &&
              wetBankSample.wetlandSuitability >
                  dryBankSample.wetlandSuitability + 0.1f)) {
            std::cerr << "  boost diag: bestWet=" << bestWet
                      << " bank=(" << wetBank.x << "," << wetBank.y
                      << ") active=" << wetBankSample.hydrologyActive
                      << " expos=" << wetBankSample.channelExposure
                      << " dens=" << wetBankSample.density << "/"
                      << dryBankSample.density << " wet="
                      << wetBankSample.wetlandSuitability << "/"
                      << dryBankSample.wetlandSuitability
                      << " envsuit="
                      << wetBankSample.environmentalSuitability << "/"
                      << dryBankSample.environmentalSuitability
                      << " elev=" << wetBankSample.elevationSuitability
                      << "/" << dryBankSample.elevationSuitability
                      << " slope=" << wetBankSample.slopeSuitability << "/"
                      << dryBankSample.slopeSuitability << std::endl;
        }
        check(bestWet > 0.15f && wetBankSample.hydrologyActive &&
                  wetBankSample.channelExposure < 0.5f &&
                  wetBankSample.density > dryBankSample.density &&
                  wetBankSample.wetlandSuitability >
                      dryBankSample.wetlandSuitability + 0.1f,
              "hydrology boosts wetland/riparian vegetation suitability");

        // Open-water lake cells suppress vegetation fully; build a low
        // elevation depression so vegetation elevation ramps are active.
        const auto bowl = std::make_shared<FunctionalTerrain>(
            [](float x, float z) {
                const float r2 = x * x + z * z;
                return 14.0f - 9.0f *
                                   std::exp(-r2 / (2.0f * 90.0f * 90.0f));
            });
        const BoundingBox lakeBounds = symmetricBounds(320.0f);
        auto bowlEnv = makeEnv(bowl, lakeBounds, 0.0f, false, 4096u);
        HydrologyConfig preserve = baseConfig(16.0f, 8000.0f);
        preserve.lakeSensitivity = 1.0f;
        auto bowlHydro = std::make_shared<HydrologyField>(
            bowl, bowlEnv.get(), lakeBounds, 0.0f, preserve);
        check(!bowlHydro->lakes().empty(), "lake fixture for vegetation");
        bowlEnv->attachHydrologyField(bowlHydro);
        auto bowlDensity = std::make_shared<VegetationDensityField>(
            bowlEnv, densityConfig, defaultVegetationProfiles());
        const HydrologyLake& lake = bowlHydro->lakes().front();
        VegetationDensitySample lakeSample;
        bowlDensity->sampleProfile(lake.center.x, lake.center.y, meadowIndex,
                                   lakeSample);
        HydrologySample lakeHydroSample;
        bowlHydro->sample(lake.center.x, lake.center.y, lakeHydroSample);
        check(lakeSample.hydrologyActive && lakeSample.density == 0.0f &&
                  lakeHydroSample.lake &&
                  lakeSample.waterProximity >=
                      lakeHydroSample.waterProximity,
              "open lake cells have zero vegetation density");
        VegetationDensitySample selected;
        check(density->selectProfile(0.0f, 0.0f, VegetationLayer::Grass, 0.1f,
                                     selected) &&
                  selected.valid,
              "hydrology-aware density integrates with profile selection");
    }

    if (failures == 0) {
        std::cout << "ok: hydrology field test (" << checks
                  << " checks, 0 failures)" << std::endl;
        return 0;
    }
    std::cerr << "hydrology field test: " << failures << "/" << checks
              << " checks failed" << std::endl;
    return 1;
}
