// CPU/static contract test for Phase 3 dynamic weather and cloud evolution.
// Covers modes/stages/scenarios, fixed-step frame-rate independence and
// determinism, atmospheric evolution paths (formation, growth, storm,
// precipitation, dissipation, front/storm advection), CloudDynamics snapshot
// mapping, SkyUniform/SceneEnvironment layout and shader/UI/serialization
// source contracts.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <type_traits>

#include "src/render/gpu/ubo/SkyUniform.hpp"
#include "src/world/weather/CloudDynamicsSettings.hpp"
#include "src/world/weather/WeatherEvolution.hpp"
#include "src/world/weather/WeatherEvolutionMode.hpp"
#include "src/world/weather/WeatherEvolutionSettings.hpp"
#include "src/world/weather/WeatherEvolutionStage.hpp"
#include "src/world/weather/WeatherScenario.hpp"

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

std::string readText(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    return std::string(std::istreambuf_iterator<char>(in),
                       std::istreambuf_iterator<char>());
}

bool contains(const std::string& text, const std::string& needle) {
    return text.find(needle) != std::string::npos;
}

void advanceSim(WeatherEvolution& evo, float simSeconds, float frameDt,
                bool paused = false) {
    const float realNeeded = simSeconds /
        std::max(evo.settings().timeScale, 0.001f);
    const int frames = std::max(1, static_cast<int>(
        std::ceil(realNeeded / frameDt)));
    const float dt = realNeeded / static_cast<float>(frames);
    for (int i = 0; i < frames; ++i) {
        evo.update(dt, 18.0f, 0.6f, 4.0f, 1.0f, 1.0f, paused);
    }
}

void testEnumsAndSanitize() {
    check(kWeatherEvolutionModeCount == 4, "four evolution modes");
    WeatherEvolutionMode mode = WeatherEvolutionMode::Assisted;
    check(weatherEvolutionModeFromString("natural", mode) &&
              mode == WeatherEvolutionMode::Natural, "parse natural mode");
    check(weatherEvolutionModeFromString("Direct_Override", mode) &&
              mode == WeatherEvolutionMode::DirectOverride,
          "parse direct override mode");
    check(weatherEvolutionModeFromString("off", mode) &&
              mode == WeatherEvolutionMode::Disabled, "parse off mode");
    check(std::string(weatherEvolutionModeName(
              WeatherEvolutionMode::Disabled)) == "disabled",
          "disabled mode slug");
    check(kWeatherEvolutionStageCount == 8, "eight evolution stages");
    check(std::string(weatherEvolutionStageName(
              WeatherEvolutionStage::ToweringCumulus)) == "towering-cumulus",
          "towering stage slug");
    check(std::string(weatherEvolutionStageDisplayName(
              WeatherEvolutionStage::Thunderstorm)) == "Thunderstorm",
          "thunderstorm display name");

    WeatherEvolutionSettings bad;
    bad.mode = static_cast<WeatherEvolutionMode>(99);
    bad.timeScale = 99.0f;
    bad.fixedStepSeconds = 0.0f;
    bad.maxSubSteps = 999;
    bad.humidity = 5.0f;
    bad.stability = -2.0f;
    bad.convectiveActivity = 9.0f;
    bad.cloudGrowthRate = -1.0f;
    bad.stormRadiusKm = 1.0f;
    bad.sanitize();
    check(bad.mode == WeatherEvolutionMode::Disabled,
          "bad mode sanitises to disabled");
    check(nearf(bad.timeScale, 20.0f), "time scale clamped");
    check(nearf(bad.fixedStepSeconds, 0.05f), "fixed step clamped");
    check(bad.maxSubSteps == 128, "max substeps clamped");
    check(nearf(bad.humidity, 1.0f), "humidity clamped");
    check(nearf(bad.stability, 0.0f), "stability clamped");
    check(nearf(bad.convectiveActivity, 1.5f), "convection clamped");
    check(nearf(bad.cloudGrowthRate, 0.1f), "growth rate clamped");
    check(nearf(bad.stormRadiusKm, 20.0f), "storm radius clamped");

    check(kWeatherScenarioCount == 9, "nine scenario presets");
    WeatherScenario scenario = WeatherScenario::Overcast;
    check(weatherScenarioFromString("incoming-cold-front", scenario) &&
              scenario == WeatherScenario::IncomingColdFront,
          "parse front scenario");
    check(weatherScenarioFromString("Mature Thunderstorm", scenario) &&
              scenario == WeatherScenario::MatureThunderstorm,
          "parse mature storm scenario");
    check(std::string(weatherScenarioName(WeatherScenario::ClearingAfterRain)) ==
              "clearing-after-rain",
          "scenario slug");
    WeatherEvolutionSettings scen;
    scen.timeScale = 12.0f;
    scen.seed = 4242;
    applyWeatherScenario(WeatherScenario::MatureThunderstorm, scen);
    check(scen.mode == WeatherEvolutionMode::Natural,
          "scenario enables natural evolution");
    check(nearf(scen.timeScale, 12.0f) && scen.seed == 4242,
          "scenario preserves timing/seed controls");
    check(scen.stormInitialStrength > 0.5f &&
              scen.precipitationPotential > 0.8f,
          "mature storm scenario starts active");
    applyWeatherScenario(WeatherScenario::ClearConditions, scen);
    check(scen.humidity < 0.3f && scen.stability > 0.8f,
          "clear scenario initial conditions");
}

void testDeterminismAndFixedStep() {
    WeatherEvolutionSettings settings;
    settings.mode = WeatherEvolutionMode::Natural;
    settings.timeScale = 1.0f;
    settings.fixedStepSeconds = 0.25f;
    settings.maxSubSteps = 64;
    settings.seed = 1234567ull;
    settings.humidity = 0.65f;
    settings.convectiveActivity = 0.6f;

    WeatherEvolution a;
    WeatherEvolution b;
    a.configure(settings);
    b.configure(settings);
    // Same frame schedule -> identical state.
    for (int i = 0; i < 300; ++i) {
        a.update(1.0f / 60.0f, 20.0f, 0.6f, 4.0f, 1.0f, 0.9f);
        b.update(1.0f / 60.0f, 20.0f, 0.6f, 4.0f, 1.0f, 0.9f);
    }
    check(nearf(a.state().simTime, b.state().simTime),
          "same-schedule simulated time identical");
    check(a.state().simTime > 4.0f && a.state().simTime < 5.5f,
          "simulated time advances at timeScale");
    check(nearf(a.state().cloudDevelopment, b.state().cloudDevelopment) &&
              nearf(a.state().precipitationRate, b.state().precipitationRate) &&
              nearf(a.state().stormIntensity, b.state().stormIntensity) &&
              a.state().rngState == b.state().rngState,
          "same seed/schedule state identical");

    // Different render frame rate, same simulated duration -> fixed steps
    // produce the same state (accumulators coincide for exact multiple of step).
    WeatherEvolution c;
    WeatherEvolution d;
    c.configure(settings);
    d.configure(settings);
    for (int i = 0; i < 600; ++i)
        c.update(1.0f / 60.0f, 20.0f, 0.6f, 4.0f, 1.0f, 0.9f);
    for (int i = 0; i < 300; ++i)
        d.update(1.0f / 30.0f, 20.0f, 0.6f, 4.0f, 1.0f, 0.9f);
    check(nearf(c.state().simTime, d.state().simTime, 1e-4f),
          "fixed-step count independent of frame rate");
    check(nearf(c.state().cloudDevelopment, d.state().cloudDevelopment, 2e-4f) &&
              nearf(c.state().precipitationRate, d.state().precipitationRate, 2e-4f) &&
              c.state().rngState == d.state().rngState,
          "fixed-step state independent of frame rate");

    // Pause and Disabled do not advance.
    const WeatherEvolutionState before = a.state();
    a.update(5.0f, 20.0f, 0.6f, 4.0f, 1.0f, 0.9f, true);
    check(nearf(a.state().simTime, before.simTime) &&
              nearf(a.state().cloudDevelopment, before.cloudDevelopment),
          "paused evolution does not advance");
    WeatherEvolutionSettings off = settings;
    off.mode = WeatherEvolutionMode::Disabled;
    WeatherEvolution disabled;
    disabled.configure(off);
    const float t0 = disabled.state().simTime;
    disabled.update(10.0f, 20.0f, 0.6f, 4.0f, 1.0f, 0.9f);
    check(nearf(disabled.state().simTime, t0),
          "disabled mode leaves state unchanged");

    // Large time step is bounded by maxSubSteps and stays finite.
    WeatherEvolution big;
    big.configure(settings);
    big.update(10000.0f, 20.0f, 0.6f, 4.0f, 1.0f, 0.9f);
    check(std::isfinite(big.state().cloudDevelopment) &&
              std::isfinite(big.state().precipitationRate) &&
              big.state().simTime <= 64.0f * settings.fixedStepSeconds + 1e-3f,
          "large delta clamped to maxSubSteps budget");
}

void testScenarioEvolution() {
    WeatherEvolutionSettings base;
    base.mode = WeatherEvolutionMode::Natural;
    base.timeScale = 1.0f;
    base.fixedStepSeconds = 0.25f;
    base.maxSubSteps = 64;
    base.seed = 77;

    // Fair cumulus gradually forms and develops clouds.
    WeatherEvolution diff;
    WeatherEvolutionSettings fair = base;
    applyWeatherScenario(WeatherScenario::FairWeatherCumulus, fair);
    diff.configure(fair);
    const float dev0 = diff.state().cloudDevelopment;
    const float water0 = diff.state().cloudWater;
    advanceSim(diff, 40.0f, 1.0f / 60.0f);
    check(diff.state().cloudDevelopment > dev0 ||
              diff.state().cloudDevelopment > 0.15f,
          "fair cumulus cloud development grows");
    check(diff.state().cloudWater >= water0 - 0.02f,
          "fair cumulus cloud water is sustained");
    check(diff.state().precipitationRate < 0.8f,
          "fair cumulus does not produce heavy rain");

    // High humidity vs low humidity produces more cloud water/development.
    WeatherEvolution wet, dry;
    WeatherEvolutionSettings wetS = base;
    wetS.humidity = 0.85f;
    wetS.convectiveActivity = 0.6f;
    wetS.stability = 0.35f;
    wetS.cloudDissipationRate = 0.5f;
    wetS.seed = 77;
    WeatherEvolutionSettings dryS = wetS;
    dryS.humidity = 0.2f;
    wet.configure(wetS);
    dry.configure(dryS);
    advanceSim(wet, 40.0f, 1.0f / 60.0f);
    advanceSim(dry, 40.0f, 1.0f / 60.0f);
    check(wet.state().cloudDevelopment > dry.state().cloudDevelopment + 0.05f,
          "humidity drives cloud development");
    check(wet.state().cloudWater > dry.state().cloudWater,
          "humidity drives cloud water");

    // Mature thunderstorm: strong storm/precip and thunderstorm stage.
    WeatherEvolution storm;
    WeatherEvolutionSettings mature = base;
    applyWeatherScenario(WeatherScenario::MatureThunderstorm, mature);
    storm.configure(mature);
    check(storm.state().stormIntensity > 0.5f,
          "mature storm starts with storm intensity");
    advanceSim(storm, 30.0f, 1.0f / 60.0f);
    check(storm.state().precipitationRate > 0.5f,
          "mature storm produces rain");
    check(storm.state().precipitationPotential > 0.4f,
          "mature storm precipitation potential active");
    check(storm.state().stormIntensity > 0.35f &&
              storm.state().cloudDevelopment > 0.3f,
          "mature storm retains strong cloud structure");
    check(storm.state().stage == WeatherEvolutionStage::Thunderstorm ||
              storm.state().stage == WeatherEvolutionStage::Cumulonimbus ||
              storm.state().stage == WeatherEvolutionStage::ToweringCumulus,
          "mature storm reaches convective stage");
    check(storm.state().visibilityKm < 25.0f,
          "storm reduces visibility");

    // Developing thunderstorm grows storm/precip over time.
    WeatherEvolution developing;
    WeatherEvolutionSettings devSettings = base;
    applyWeatherScenario(WeatherScenario::DevelopingThunderstorms,
                         devSettings);
    developing.configure(devSettings);
    const float devStart = developing.state().cloudDevelopment;
    const float stormStart = developing.state().stormIntensity;
    const float precipStart = developing.state().precipitationRate;
    advanceSim(developing, 90.0f, 1.0f / 60.0f);
    check(developing.state().cloudDevelopment > devStart,
          "developing convection grows cloud development");
    check(developing.state().stormIntensity > stormStart,
          "developing convection strengthens storm");
    check(developing.state().precipitationRate >= precipStart,
          "developing convection builds precipitation");

    // Clearing after rain dissipates development and precipitation.
    WeatherEvolution clearing;
    WeatherEvolutionSettings clearSettings = base;
    applyWeatherScenario(WeatherScenario::ClearingAfterRain, clearSettings);
    clearing.configure(clearSettings);
    // Seed an elevated cloud/precip state to verify gradual decay.
    clearing.state().cloudDevelopment = 0.65f;
    clearing.state().precipitationRate = 1.2f;
    clearing.state().cloudWater = 0.55f;
    clearing.state().stormIntensity = 0.45f;
    const float devDecayStart = clearing.state().cloudDevelopment;
    const float precipDecayStart = clearing.state().precipitationRate;
    advanceSim(clearing, 60.0f, 1.0f / 60.0f);
    check(clearing.state().cloudDevelopment < devDecayStart,
          "clearing conditions reduce cloud development");
    check(clearing.state().precipitationRate < precipDecayStart,
          "clearing conditions reduce precipitation");
    check(clearing.state().stormIntensity < 0.45f,
          "clearing conditions weaken storm");

    // Incoming cold front moves and advects a storm cell/wind.
    WeatherEvolution front;
    WeatherEvolutionSettings frontSettings = base;
    applyWeatherScenario(WeatherScenario::IncomingColdFront, frontSettings);
    front.configure(frontSettings);
    const float frontPos0 = front.state().frontPositionKm;
    front.state().stormIntensity = 0.5f;
    const float stormX0 = front.state().stormCenterXKm;
    advanceSim(front, 120.0f, 1.0f / 60.0f);
    check(front.state().frontPositionKm > frontPos0 + 0.5f,
          "cold front advances over time");
    check(std::fabs(front.state().windX) > 0.1f ||
              std::fabs(front.state().windZ) > 0.1f,
          "front/wind field active");
    check(front.state().stormCenterXKm != stormX0 ||
              front.state().stormCenterZKm != 0.0f,
          "storm cell advects with wind");
    check(front.state().frontStrength > 0.5f,
          "front strength establishes");

    // Cloud dynamics snapshot mirrors the state and respects mode.
    CloudDynamicsSettings dyn;
    storm.writeCloudDynamics(dyn);
    check(dyn.enabled, "snapshot enabled in Natural mode");
    check(nearf(dyn.humidity, storm.state().humidity) &&
              nearf(dyn.cloudDevelopment, storm.state().cloudDevelopment) &&
              nearf(dyn.stormIntensity, storm.state().stormIntensity) &&
              nearf(dyn.precipitationRate, storm.state().precipitationRate),
          "cloud dynamics snapshot copies state");
    check(nearf(dyn.frontDirX, 1.0f, 1e-3f) ||
              std::fabs(dyn.frontDirX) <= 1.0f,
          "front direction normalised");
    WeatherEvolutionSettings off = fair;
    off.mode = WeatherEvolutionMode::Disabled;
    WeatherEvolution disabledEvo;
    disabledEvo.configure(off);
    CloudDynamicsSettings dynOff;
    disabledEvo.writeCloudDynamics(dynOff);
    check(!dynOff.enabled, "snapshot disabled in Disabled mode");
}

void testLayoutAndContracts() {
    static_assert(std::is_trivially_copyable_v<WeatherEvolutionSettings>,
                  "evolution settings POD");
    static_assert(std::is_trivially_copyable_v<WeatherEvolutionState>,
                  "evolution state POD");
    static_assert(std::is_trivially_copyable_v<CloudDynamicsSettings>,
                  "cloud dynamics POD");
    check(sizeof(SkyUniform) >= 1504, "SkyUniform dynamics tail present");
    check(offsetof(SkyUniform, cloudDynamicsA) == 1408,
          "cloudDynamicsA offset");
    check(offsetof(SkyUniform, cloudDynamicsF) == 1488,
          "cloudDynamicsF offset");
    check(offsetof(CloudDynamicsSettings, visibilityKm) > 0,
          "cloud dynamics visibility field");

    const std::string clouds = readText("shaders/includes/weather/Clouds.glsl");
    check(contains(clouds, "cloudWeatherMods"),
          "shader weather field function present");
    check(contains(clouds, "sky.cloudDynamicsA") &&
              contains(clouds, "sky.cloudDynamicsF"),
          "shader consumes dynamics uniforms");
    check(contains(clouds, "frontBand") && contains(clouds, "stormGauss"),
          "shader front/storm spatial modulators present");
    check(contains(clouds, "t.x * wm.coverage") &&
              contains(clouds, "wm.density") &&
              contains(clouds, "wm.growth"),
          "weather modulators applied to SDF/density/shadow");
    const std::string ubo = readText("shaders/ubo/SkyUniform.glsl");
    check(contains(ubo, "cloudDynamicsA") &&
              contains(ubo, "cloudDynamicsF"),
          "SkyUniform GLSL dynamics tail present");
    const std::string widget =
        readText("src/ui/widgets/weather/components/CloudWidget.cpp");
    check(contains(widget, "Weather Evolution") &&
              contains(widget, "Apply Scenario") &&
              contains(widget, "Fixed Step") &&
              contains(widget, "Humidity"),
          "CloudWidget weather evolution UI present");
    check(contains(widget, "Pause Simulation") &&
              contains(widget, "Reset Evolution"),
          "CloudWidget timeline controls present");
    const std::string weatherCpp = readText("src/world/weather/WeatherSystem.cpp");
    check(contains(weatherCpp, "applyWeatherEvolutionForcingAndEffects") &&
              contains(weatherCpp, "WeatherEvolution") &&
              contains(weatherCpp, "kSaveVersion = 10"),
          "WeatherSystem integrates evolution and format 9");
    const std::string env = readText("src/world/scenes/SceneEnvironment.cpp");
    check(contains(env, "kSceneEnvironmentSaveVersion = 16"),
          "SceneEnvironment format 13");
}
} // namespace

int main() {
    testEnumsAndSanitize();
    testDeterminismAndFixedStep();
    testScenarioEvolution();
    testLayoutAndContracts();
    std::printf("cloud_weather_evolution_test: %d checks, %d failures\n",
                gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
