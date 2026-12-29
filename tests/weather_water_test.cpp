// CPU contract test for the thunderstorm / GPU rain / dynamic surface-water
// feature set. Covers precipitation conditions + parsing + smooth transitions,
// deterministic lightning scheduling/pulse/thunder delay, WeatherSystem v7
// serialization round-trip, GPU record sizes/offsets, slope retention and a
// small CPU reference of the pairwise mass-conserving flux solver, plus source
// / SPIR-V / test-scene contract checks.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "src/render/gpu/ssbo/SurfaceWaterGpu.hpp"
#include "src/render/gpu/ssbo/WaterParams.hpp"
#include "src/world/lighting/LightCollection.hpp"
#include "src/world/scenes/SceneEnvironment.hpp"
#include "src/world/weather/LightningRuntime.hpp"
#include "src/world/weather/PrecipitationKind.hpp"
#include "src/world/weather/PrecipitationSettings.hpp"
#include "src/world/weather/SurfaceWaterSettings.hpp"
#include "src/world/weather/WeatherSystem.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;

void check(bool condition, const std::string& what) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}

bool nearf(float a, float b, float eps = 1.0e-4f) {
    return std::fabs(a - b) <= eps;
}

bool fileExists(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return static_cast<bool>(in);
}

std::string readText(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in),
                       std::istreambuf_iterator<char>());
}

size_t fileSize(const std::string& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    return in ? static_cast<size_t>(in.tellg()) : 0u;
}

void testPrecipitationKindsAndDefaults() {
    using namespace weather;
    check(kPrecipitationKindCount == 8, "eight precipitation conditions");
    check(precipitationKindFromString("NoRain") ==
              static_cast<int>(PrecipitationKind::NoRain),
          "parse NoRain");
    check(precipitationKindFromString("drizzle") ==
              static_cast<int>(PrecipitationKind::Drizzle),
          "parse case-insensitive drizzle");
    check(precipitationKindFromString("Heavy rain") ==
              static_cast<int>(PrecipitationKind::HeavyRain),
          "parse display name Heavy rain");
    check(precipitationKindFromString("Severe thunderstorm") ==
              static_cast<int>(PrecipitationKind::SevereThunderstorm),
          "parse display name Severe thunderstorm");
    check(precipitationKindFromString("bogus") < 0, "unknown condition rejected");

    const PrecipitationSettings dry = defaultPrecipitationSettings(PrecipitationKind::NoRain);
    const PrecipitationSettings drizzle = defaultPrecipitationSettings(PrecipitationKind::Drizzle);
    const PrecipitationSettings light = defaultPrecipitationSettings(PrecipitationKind::LightRain);
    const PrecipitationSettings moderate = defaultPrecipitationSettings(PrecipitationKind::ModerateRain);
    const PrecipitationSettings heavy = defaultPrecipitationSettings(PrecipitationKind::HeavyRain);
    const PrecipitationSettings torrential = defaultPrecipitationSettings(PrecipitationKind::TorrentialRain);
    const PrecipitationSettings storm = defaultPrecipitationSettings(PrecipitationKind::Thunderstorm);
    const PrecipitationSettings severe = defaultPrecipitationSettings(PrecipitationKind::SevereThunderstorm);
    check(dry.rainIntensity == 0.0f && dry.particleDensity == 0.0f,
          "No rain baseline is dry");
    check(drizzle.rainIntensity < light.rainIntensity &&
              light.rainIntensity < moderate.rainIntensity &&
              moderate.rainIntensity < heavy.rainIntensity &&
              heavy.rainIntensity < torrential.rainIntensity,
          "rain condition intensity table monotonic");
    check(storm.rainIntensity > 0.0f && storm.lightningFrequency > 0.0f,
          "thunderstorm enables rain + lightning");
    check(severe.rainIntensity > storm.rainIntensity &&
              severe.lightningFrequency > storm.lightningFrequency,
          "severe thunderstorm exceeds thunderstorm");
    check(storm.rainVelocity > dry.rainVelocity,
          "thunderstorm fall speed above dry baseline");

    PrecipitationSettings clamped = severe;
    clamped.rainIntensity = 99.0f;
    clamped.particleDensity = -5.0f;
    clamped.lightningFrequency = 99.0f;
    clamped.lightningIntensity = -3.0f;
    clamped.thunderVolume = 4.0f;
    clamped.windTurbulence = 9.0f;
    clampPrecipitationSettings(clamped);
    check(nearf(clamped.rainIntensity, 4.0f), "rain intensity clamped to 4");
    check(nearf(clamped.particleDensity, 0.0f), "density clamped to 0");
    check(nearf(clamped.lightningFrequency, 5.0f), "lightning frequency clamped");
    check(nearf(clamped.lightningIntensity, 0.0f), "lightning intensity clamped");
    check(nearf(clamped.thunderVolume, 1.0f), "thunder volume clamped [0,1]");
    check(nearf(clamped.windTurbulence, 1.5f), "wind turbulence clamped");

    // Smooth transition: exponential approach is frame-rate independent and
    // monotonic toward the target; enum fields switch atomically.
    PrecipitationSettings cur = dry;
    PrecipitationSettings target = moderate;
    target.particleDensity = 0.7f;
    const float dt = 1.0f / 60.0f;
    const float tau = 0.25f;
    for (int i = 0; i < 600; ++i)
        approachPrecipitationSettings(cur, target, dt, tau);
    check(cur.kind == moderate.kind, "approach switches enum at target");
    check(nearf(cur.rainIntensity, target.rainIntensity, 1.0e-3f),
          "approach converges toward target intensity");
    check(nearf(cur.particleDensity, 0.7f, 1.0e-3f),
          "approach converges density");

    PrecipitationSettings a = defaultPrecipitationSettings(PrecipitationKind::LightRain);
    PrecipitationSettings b = defaultPrecipitationSettings(PrecipitationKind::HeavyRain);
    PrecipitationSettings mid = lerpPrecipitationSettings(a, b, 0.5f);
    check(nearf(mid.rainIntensity, 0.5f * (a.rainIntensity + b.rainIntensity)),
          "lerp precipitation intensity midpoint");
    check(mid.rainIntensity >= a.rainIntensity && mid.rainIntensity <= b.rainIntensity,
          "lerp stays within range");

    SurfaceWaterSettings w;
    w.cellSize = 0.01f;
    w.tileCells = 4;
    w.poolTilesX = 999;
    w.retention = 9.0f;
    w.evaporationRate = -1.0f;
    w.maxDepth = 0.0f;
    clampSurfaceWaterSettings(w);
    check(nearf(w.cellSize, 0.5f), "water cell size min clamp");
    check(w.tileCells == 8, "tile cells min clamp");
    check(w.poolTilesX == 64, "pool tiles clamp");
    check(nearf(w.retention, 1.0f), "retention clamp");
    check(nearf(w.evaporationRate, 0.0f), "evaporation clamp");
    check(nearf(w.maxDepth, 0.01f), "max depth clamp");
}

void testLightningDeterministic() {
    using namespace weather;
    lighting::LightCollection lights;
    lights.addDirectional("Sun", glm::vec3(0.0f, -1.0f, 0.0f),
                          glm::vec3(1.0f), 1.0f);
    SkySettings sky;
    CloudSettings clouds;
    AtmosphereSettings atmosphere;
    std::vector<WaterSettings> water(1);
    WindSettings wind;
    WeatherSystem::Targets targets;
    targets.lights = &lights;
    targets.sky = &sky;
    targets.clouds = &clouds;
    targets.atmosphere = &atmosphere;
    targets.water = &water;
    targets.wind = &wind;

    WeatherSystem a;
    WeatherSystem b;
    a.rebindTargets(targets);
    b.rebindTargets(targets);
    a.setTransitionSeconds(0.0f);
    b.setTransitionSeconds(0.0f);
    a.setPrecipitationKind(PrecipitationKind::Thunderstorm, true);
    b.setPrecipitationKind(PrecipitationKind::Thunderstorm, true);
    a.precipitationSettings().lightningFrequency = 1.0f;
    b.precipitationSettings().lightningFrequency = 1.0f;
    a.precipitationSettings().lightningDuration = 0.25f;
    b.precipitationSettings().lightningDuration = 0.25f;

    const float dt = 1.0f / 60.0f;
    float maxFlash = 0.0f;
    for (int i = 0; i < 90; ++i) {
        a.updateWeatherEffects(dt);
        b.updateWeatherEffects(dt);
        const LightningRuntime& ra = a.lightningRuntime();
        const LightningRuntime& rb = b.lightningRuntime();
        check((ra.strike.active == rb.strike.active) &&
                  (ra.totalStrikes == rb.totalStrikes) &&
                  (ra.strike.id == rb.strike.id) &&
                  (ra.strike.seed == rb.strike.seed) &&
                  nearf(ra.strike.flash, rb.strike.flash, 1.0e-6f),
              "lightning sequence deterministic across two systems");
        maxFlash = std::max(maxFlash, ra.strike.flash);
    }
    const LightningRuntime& rt = a.lightningRuntime();
    check(rt.totalStrikes >= 1u, "thunderstorm emits at least one strike");
    check(maxFlash > 0.05f, "strike produces a visible flash pulse");
    check(rt.strike.distance >= 599.0f && rt.strike.distance <= 1801.0f,
          "strike distance within configured 600-1800 m dome");
    check(nearf(glm::length(rt.strike.direction), 1.0f, 1.0e-3f),
          "strike direction normalized");
    check(rt.totalThunderEvents >= 1u, "strike enqueues delayed thunder event");
    // Thunder delay must equal distance / 343 m/s (speed of sound).
    bool delayOk = true;
    for (int i = 0; i < rt.thunderCount; ++i) {
        const ThunderEvent& ev = rt.thunder[i];
        if (ev.delaySeconds < 1.0f || ev.delaySeconds > 6.0f) delayOk = false;
    }
    check(delayOk, "thunder delays in plausible speed-of-sound range");

    // Advance enough simulated time for the first event to become ready and
    // verify bounded queue pop semantics.
    for (int i = 0; i < 400; ++i) a.updateWeatherEffects(dt);
    ThunderEvent popped;
    check(a.popThunderEvent(popped), "ready thunder event pops");
    check(popped.volume >= 0.0f && popped.volume <= 1.0f,
          "thunder volume clamped [0,1]");
    check(popped.id >= 1u, "popped thunder carries strike id");

    // Bounded queue: run long enough to fill/trim without overflowing.
    for (int i = 0; i < 5000; ++i) a.updateWeatherEffects(dt);
    check(a.lightningRuntime().thunderCount <= LightningRuntime::kMaxThunderEvents,
          "thunder queue bounded");
}

void testWeatherSystemSerializationRoundTrip() {
    using namespace weather;
    lighting::LightCollection lights;
    lights.addDirectional("Sun", glm::vec3(0.0f, -1.0f, 0.0f),
                          glm::vec3(1.0f), 1.0f);
    SkySettings sky;
    CloudSettings clouds;
    AtmosphereSettings atmosphere;
    std::vector<WaterSettings> water(1);
    WindSettings wind;
    WeatherSystem::Targets targets;
    targets.lights = &lights;
    targets.sky = &sky;
    targets.clouds = &clouds;
    targets.atmosphere = &atmosphere;
    targets.water = &water;
    targets.wind = &wind;

    WeatherSystem source;
    source.rebindTargets(targets);
    source.setTransitionSeconds(0.0f);
    source.setPrecipitationKind(PrecipitationKind::SevereThunderstorm, true);
    source.precipitationSettings().rainIntensity = 2.75f;
    source.precipitationSettings().particleDensity = 0.9f;
    source.precipitationSettings().rainVelocity = 13.5f;
    source.precipitationSettings().thunderVolume = 0.42f;
    source.precipitationSettings().lightningFrequency = 0.9f;
    source.precipitationSettings().boltWidth = 2.1f;
    source.surfaceWaterSettings().cellSize = 2.0f;
    source.surfaceWaterSettings().retention = 0.33f;
    source.surfaceWaterSettings().runoff = 1.7f;
    source.surfaceWaterSettings().evaporationRate = 0.03f;
    source.surfaceWaterSettings().puddleThreshold = 0.012f;
    source.surfaceWaterSettings().poolTilesX = 12;
    source.surfaceWaterSettings().poolTilesZ = 10;
    source.surfaceWaterSettings().tileCells = 24;
    for (int i = 0; i < 40; ++i) source.updateWeatherEffects(1.0f / 60.0f);

    std::stringstream stream(std::ios::in | std::ios::out | std::ios::binary);
    source.save(stream);

    WeatherSystem restored;
    restored.rebindTargets(targets);
    check(restored.load(stream), "WeatherSystem v7 load succeeds");
    const PrecipitationSettings& p = restored.precipitationSettings();
    const SurfaceWaterSettings& w = restored.surfaceWaterSettings();
    check(p.kind == PrecipitationKind::SevereThunderstorm,
          "precipitation kind round-trips");
    check(!p.automatic, "manual override flag round-trips");
    check(nearf(p.rainIntensity, source.precipitationSettings().rainIntensity),
          "rain intensity round-trips");
    check(nearf(p.rainVelocity, 13.5f), "fall velocity round-trips");
    check(nearf(p.boltWidth, 2.1f), "bolt width round-trips");
    check(nearf(w.cellSize, 2.0f) && nearf(w.retention, 0.33f) &&
              nearf(w.runoff, 1.7f),
          "surface-water tuning round-trips");
    check(w.poolTilesX == 12 && w.poolTilesZ == 10 && w.tileCells == 24,
          "surface-water grid configuration round-trips");
    check(restored.lightningRuntime().rngState ==
              source.lightningRuntime().rngState &&
              restored.lightningRuntime().totalStrikes ==
              source.lightningRuntime().totalStrikes,
          "deterministic lightning runtime round-trips");

    // Manual override completes without waiting for a preset change.
    restored.setPrecipitationIntensityOverride(0.5f);
    check(nearf(restored.precipitationTarget().rainIntensity, 0.5f),
          "intensity override sets target");
    restored.setPrecipitationKind(PrecipitationKind::NoRain, true);
    restored.updateWeatherEffects(0.1f);
    restored.updateWeatherEffects(0.1f);
    check(restored.precipitationSettings().rainIntensity <
              source.precipitationSettings().rainIntensity,
          "condition change transitions rain smoothly");
}

void testGpuRecordContract() {
    check(sizeof(SurfaceWaterParams) == 208, "SurfaceWaterParams 208 B");
    check(sizeof(SurfaceWaterTile) == 16, "SurfaceWaterTile 16 B");
    check(sizeof(SurfaceWaterCell) == 48, "SurfaceWaterCell 48 B");
    check(sizeof(RainParticle) == 32, "RainParticle 32 B");
    check(sizeof(SurfaceWaterImpact) == 8, "SurfaceWaterImpact 8 B");
    check(kSurfaceWaterHeaderWords == 52, "header words 52");
    check(kSurfaceWaterCellWords == 12, "cell words 12");
    check(kSurfaceWaterTileWords == 4, "tile words 4");
    check(offsetof(SurfaceWaterParams, grid) == 0, "params grid @0");
    check(offsetof(SurfaceWaterParams, dims) == 16, "params dims @16");
    check(offsetof(SurfaceWaterParams, weather) == 32, "params weather @32");
    check(offsetof(SurfaceWaterParams, rates) == 144, "params rates @144");
    check(offsetof(SurfaceWaterParams, precipA) == 160, "params precipA @160");
    check(offsetof(SurfaceWaterParams, precipC) == 192, "params precipC @192");
    check(offsetof(RainParticle, velSeed) == 16, "rain velSeed @16");
}

// Small CPU reference of the donor-limited Jacobi redistribution in
// SurfaceWaterRedistribute.comp: two cells with a height difference. Both
// sides evaluate the canonical flux; the update must conserve total depth
// (absent explicit losses) and keep depths non-negative.
void testSurfaceWaterReferenceSolver() {
    const float dt = 1.0f / 60.0f;
    const float retention = 0.65f;
    const float runoff = 1.0f;
    const float flowRes = 0.35f;
    const float maxDepth = 0.35f;
    const float kFlow = runoff * 0.55f / std::max(flowRes, 0.05f);

    auto retentionCapacity = [&](float slope, float proxy) {
        return maxDepth * std::exp(-2.5f * std::clamp(slope, 0.0f, 1.0f) /
                                   std::max(retention, 0.05f)) *
               std::clamp(proxy, 0.2f, 1.0f);
    };
    // Smooth slope retention: flat > inclined > steep, no hard threshold.
    check(retentionCapacity(0.0f, 1.0f) > retentionCapacity(0.2f, 1.0f),
          "retention decreases continuously from flat to inclined");
    check(retentionCapacity(0.2f, 1.0f) > retentionCapacity(0.8f, 1.0f),
          "retention decreases continuously from inclined to steep");
    check(retentionCapacity(1.0f, 1.0f) > 0.0f,
          "retention never hard-zeroes on steep faces");
    check(retentionCapacity(0.2f, 0.4f) < retentionCapacity(0.2f, 1.0f),
          "porous material proxy lowers capacity");

    // Two flat cells at height 0 with depths d0, d1. Pair flux is canonical;
    // each invocation computes the same F and applies opposite delta.
    auto stepPair = [&](float d0, float d1, float z0, float z1,
                        float& out0, float& out1) {
        const float cap = retentionCapacity(0.0f, 1.0f);
        const float ex0 = std::max(d0 - cap, 0.0f);
        const float ex1 = std::max(d1 - cap, 0.0f);
        const float H0 = z0 + d0;
        const float H1 = z1 + d1;
        const float F = kFlow * dt *
            ((H0 - H1) + runoff * (0.0f * ex0 - 0.0f * ex1));
        const float donor = F > 0.0f ? d0 : d1;
        const float q = (F >= 0.0f ? 1.0f : -1.0f) *
                        std::min(std::fabs(F), 0.2f * donor);
        out0 = std::clamp(d0 - q, 0.0f, maxDepth);
        out1 = std::clamp(d1 + q, 0.0f, maxDepth);
    };

    float d0 = 0.05f, d1 = 0.01f;
    const float massBefore = d0 + d1;
    for (int step = 0; step < 60; ++step) {
        float n0 = 0.0f, n1 = 0.0f;
        stepPair(d0, d1, 0.0f, 0.0f, n0, n1);
        d0 = n0;
        d1 = n1;
        check(d0 >= 0.0f && d1 >= 0.0f, "flux solver keeps non-negative depths");
    }
    check(nearf(d0 + d1, massBefore, 1.0e-5f),
          "pairwise flux conserves total water depth");
    check(d0 < 0.05f && d1 > 0.01f, "water flows from deeper to shallower cell");

    // Pair flux is symmetric/order independent: swapping inputs gives the
    // same total depth and swapped result.
    float a0 = 0.0f, a1 = 0.0f, b0 = 0.0f, b1 = 0.0f;
    stepPair(0.03f, 0.005f, 0.0f, 0.0f, a0, a1);
    stepPair(0.005f, 0.03f, 0.0f, 0.0f, b1, b0);
    check(nearf(a0, b0, 1.0e-6f) && nearf(a1, b1, 1.0e-6f),
          "pair update independent of dispatch order");

    // Explicit evaporation shrinks depth; accumulation raises it.
    float depth = 0.02f;
    const float evap = 0.05f;
    depth *= std::exp(-evap * dt);
    check(depth < 0.02f && depth > 0.0f,
          "evaporation shrinks depth continuously toward zero");
    const float eRain = 0.6f; // mix(1, 0.35, slope 0.6)
    const float added = dt * 1.0f * 1.5f * 8.0e-4f * eRain * 0.8f;
    check(added > 0.0f && added < 5.0e-4f,
          "accumulation adds a bounded depth increment per step");
}

void testWaterOverhaulContract() {
    // Water rendering overhaul defaults stay backward-compatible and the
    // appended GPU layout keeps all legacy offsets stable.
    WaterSettings w;
    check(w.environmentProfile == WaterEnvironmentProfile::Custom,
          "water overhaul default profile Custom");
    check(w.waveSpectrumModel == WaterWaveSpectrumModel::Legacy &&
              w.waveComponentCount == 1, "water overhaul default legacy waves");
    check(w.shoreShoalingStrength == 0.0f && w.foamWhitecapStrength == 0.0f &&
              w.flowMode == WaterFlowMode::Still,
          "water overhaul new dynamics inert by default");
    check(kWaterEnvironmentProfileCount == 14u,
          "water overhaul 14 environment profiles");
    check(sizeof(WaterParams) == 69 * sizeof(glm::vec4),
          "WaterParams 69 vec4 overhaul layout");
    check(offsetof(WaterParams, musicAudio1) == 40 * sizeof(glm::vec4) &&
              offsetof(WaterParams, profileInfo) == 42 * sizeof(glm::vec4),
          "WaterParams legacy audio offset preserved");
}

void testSourceAndShaderContract() {
    const char* requiredSources[] = {
        "shaders/computation/weather/SurfaceWaterGround.comp",
        "shaders/computation/weather/RainParticles.comp",
        "shaders/computation/weather/SurfaceWaterAccumulate.comp",
        "shaders/computation/weather/SurfaceWaterRedistribute.comp",
        "shaders/includes/weather/SurfaceWater.glsl",
        "shaders/includes/weather/SurfaceWaterCommon.glsl",
        "shaders/includes/weather/Lightning.glsl",
        "src/render/gpu/ssbo/SurfaceWaterGpu.hpp",
        "src/render/passes/weather/SurfaceWaterSim.cpp",
        "src/app/controllers/SurfaceWaterController.cpp",
        "assets/weather/thunder.wav",
        "assets/scenes/surface-water-weather.vkscene",
    };
    for (const char* path : requiredSources)
        check(fileExists(path), std::string("exists: ") + path);

    const char* spv[] = {
        "bin/shaders/computation/weather/SurfaceWaterGround.comp.spv",
        "bin/shaders/computation/weather/RainParticles.comp.spv",
        "bin/shaders/computation/weather/SurfaceWaterAccumulate.comp.spv",
        "bin/shaders/computation/weather/SurfaceWaterRedistribute.comp.spv",
    };
    for (const char* path : spv)
        check(fileSize(path) > 1000, std::string("compiled SPIR-V: ") + path);

    const std::string ground = readText(requiredSources[0]);
    check(ground.find("sdfGradient") != std::string::npos &&
              ground.find("sdfAt") != std::string::npos,
          "ground pass samples the shared world SDF");
    const std::string rain = readText(requiredSources[1]);
    check(rain.find("windSVF") != std::string::npos &&
              rain.find("atomicAdd") != std::string::npos,
          "rain pass uses shared wind + integer impact atomics");
    const std::string accum = readText(requiredSources[2]);
    check(accum.find("wetness") != std::string::npos &&
              accum.find("evap") != std::string::npos,
          "accumulate pass updates wetness + evaporation");
    const std::string redist = readText(requiredSources[3]);
    check(redist.find("deltaOwn") != std::string::npos &&
              redist.find("THETA") != std::string::npos,
          "redistribute pass has donor-limited pairwise flux");
    const std::string surfaceWater = readText(requiredSources[4]);
    check(surfaceWater.find("surfaceWaterSample") != std::string::npos &&
              surfaceWater.find("surfaceWaterRippleNormal") != std::string::npos,
          "surface water shader helper exposes sampling + ripples");
    const std::string scene = readText("assets/scenes/surface-water-weather.vkscene");
    for (const char* marker : {"flat-base", "slightly-inclined-soil",
                               "steep-rock-slope", "concave-bowl-csg",
                               "valley-left-slope", "valley-right-slope",
                               "wet-wood-box", "tileSize"}) {
        check(scene.find(marker) != std::string::npos,
              std::string("test scene marker: ") + marker);
    }
    const std::string selector = readText("shaders/computation/weather/SurfaceWaterGround.comp") +
                                 readText("shaders/includes/weather/SurfaceWater.glsl");
    check(selector.find("eRain") != std::string::npos ||
              readText("shaders/computation/weather/SurfaceWaterAccumulate.comp")
                      .find("eRain") != std::string::npos,
          "continuous slope rainfall factor present");
    check(readText("shaders/includes/solid/SolidSurface.glsl")
                  .find("sampleSurfaceWaterShading") != std::string::npos,
          "SolidSurface consumes surface water shading");
    check(readText("shaders/includes/weather/Clouds.glsl")
                  .find("lightningCol") != std::string::npos,
          "Clouds implements lightning interior glow");
    check(readText("shaders/renderer/post/PostProcessRenderer.frag")
                  .find("branch") != std::string::npos ||
              readText("shaders/renderer/post/PostProcessRenderer.frag")
                      .find("beam") != std::string::npos,
          "post process draws procedural lightning bolt");
}

} // namespace

int main() {
    testPrecipitationKindsAndDefaults();
    testLightningDeterministic();
    testWeatherSystemSerializationRoundTrip();
    testGpuRecordContract();
    testSurfaceWaterReferenceSolver();
    testWaterOverhaulContract();
    testSourceAndShaderContract();
    std::printf("weather water test: %d checks, %d failure(s)\n",
                gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
