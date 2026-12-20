// Deterministic fixed-step WeatherSystem test: transitions, wind/cloud/water/
// fog/snow/day-night channels driven by exact step counts and seeds, never by
// wall-clock or render frame rate.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "src/core/animation/AnimationJson.hpp"
#include "src/core/animation/AnimationSimulationRuntime.hpp"
#include "src/core/types/WaterSettings.hpp"
#include "src/world/lighting/LightCollection.hpp"
#include "src/world/weather/WeatherSystem.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;
void check(bool cond, const char* what) {
    ++gChecks;
    if (!cond) { ++gFailures; std::fprintf(stderr, "FAIL: %s\n", what); }
}
void checkNear(double a, double b, double eps, const char* what) {
    ++gChecks;
    if (!(std::fabs(a - b) <= eps)) {
        ++gFailures;
        std::fprintf(stderr, "FAIL: %s (got %.8f expected %.8f)\n", what, a, b);
    }
}

struct Rig {
    lighting::LightCollection lights;
    SkySettings sky;
    CloudSettings clouds;
    AtmosphereSettings atmosphere;
    std::vector<WaterSettings> water{WaterSettings{}};
    weather::WindSettings wind;
    weather::WeatherSystem system;

    Rig() {
        system.configure(targets());
        system.applyImmediately();
    }
    weather::WeatherSystem::Targets targets() {
        weather::WeatherSystem::Targets t;
        t.lights = &lights;
        t.sky = &sky;
        t.clouds = &clouds;
        t.atmosphere = &atmosphere;
        t.water = &water;
        t.wind = &wind;
        return t;
    }
};

void testWeatherFixedStepDeterminism() {
    Rig a;
    Rig b;
    const auto script = [](Rig& r) {
        r.system.setTransitionSeconds(1.5f);
        r.system.setPreset(weather::Preset::Rain);
        r.system.setSeason(weather::Season::Winter);
        r.system.setTimeOfDay(weather::TimeOfDay::Sunset);
        r.system.setSeasonScroll(2.25f);
    };
    script(a);
    script(b);
    // Same exact fixed steps -> bit-identical state.
    for (int i = 0; i < 120; ++i) {
        a.system.update(1.0f / 60.0f);
        b.system.update(1.0f / 60.0f);
    }
    check(a.system.transitioning() == b.system.transitioning(), "weather transitions same state");
    checkNear(a.sky.horizonColor.r, b.sky.horizonColor.r, 1e-7, "sky horizon deterministic");
    checkNear(a.clouds.lowCoverage, b.clouds.lowCoverage, 1e-7, "cloud coverage deterministic");
    checkNear(a.atmosphere.density, b.atmosphere.density, 1e-12, "fog density deterministic");
    checkNear(a.wind.fbmAmplitude, b.wind.fbmAmplitude, 1e-7, "wind deterministic");
    checkNear(a.water[0].waterColor.r, b.water[0].waterColor.r, 1e-7, "water tint deterministic");
    checkNear(a.sky.moon.orbitPhaseDeg, b.sky.moon.orbitPhaseDeg, 1e-5, "moon/day-night orbit deterministic");

    // Different frame-rate slicing over the same fixed-step digests must agree
    // within explicit numeric tolerance (no wall-clock dependency).
    Rig c;
    script(c);
    for (int i = 0; i < 240; ++i) c.system.update(1.0f / 120.0f);
    checkNear(a.sky.horizonColor.r, c.sky.horizonColor.r, 1e-3, "weather independent of step slicing");
    checkNear(a.clouds.lowCoverage, c.clouds.lowCoverage, 1e-3, "clouds independent of step slicing");
    checkNear(a.water[0].waterColor.r, c.water[0].waterColor.r, 1e-3, "water independent of step slicing");
    checkNear(a.sky.moon.orbitPhaseDeg, c.sky.moon.orbitPhaseDeg, 1e-2, "moon orbit independent of slicing");

    // Deterministic simulation channels with recorded seed.
    AnimationSimulationConfig sim;
    sim.fixedTimeStep = 1.0 / 60.0;
    sim.seed = 31337;
    sim.weather.type = geojson::Value::Type::Object;
    geojson::Value preset; preset.type = geojson::Value::Type::String; preset.string = "Snow";
    geojson::Value season; season.type = geojson::Value::Type::String; season.string = "Winter";
    geojson::Value tod; tod.type = geojson::Value::Type::String; tod.string = "Night";
    animationJsonSetMember(sim.weather, "preset", preset);
    animationJsonSetMember(sim.weather, "season", season);
    animationJsonSetMember(sim.weather, "timeOfDay", tod);
    AnimationSimulationRuntime r1, r2;
    r1.configure(sim, 1.0 / 30.0, 0);
    r2.configure(sim, 1.0 / 24.0, 0);
    r1.seekTo(4.0);
    r2.seekTo(4.0);
    check(r1.state().contentHash() == r2.state().contentHash(), "seeded simulation same fixed steps/frame rate");
    check(r1.state().snow > 0.0 && r1.state().windAmplitude >= 0.0 &&
          r1.state().cloudCoverage > 0.0, "seeded weather channels active");
    check(sim.seed == 31337 && r1.state().seed == 31337, "simulation seed recorded");
    AnimationSimulationRuntime r3;
    AnimationSimulationConfig other = sim;
    other.seed = 99999;
    r3.configure(other, 1.0 / 30.0, 0);
    r3.seekTo(4.0);
    check(r3.state().contentHash() != r1.state().contentHash(), "different seed changes seeded channels");
}

} // namespace

int main() {
    testWeatherFixedStepDeterminism();
    std::printf("animation weather test: %d checks, %d failure(s)\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
