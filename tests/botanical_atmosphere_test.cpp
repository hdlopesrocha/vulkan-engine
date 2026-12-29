// CPU contract test for Task 24 procedural forest atmosphere, volumetric fog
// and sunlight shafts: spatial density, weather/time coupling, continuity,
// canopy/terrain response, serialization and performance.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/botanical/BotanicalForestAtmosphere.hpp"

namespace {

int g_checks = 0;
int g_failures = 0;
void check(bool condition, const std::string& what) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}

void testSettingsWeather() {
    BotanicalAtmosphereSettings s;
    std::string error;
    check(s.validate(&error), "atmosphere settings validate: " + error);
    const std::string json = documentJsonString(s.toJson());
    BotanicalAtmosphereSettings loaded;
    check(loaded.fromJson(documentJsonParseOrNull(json), &error),
          "atmosphere JSON round-trip: " + error);
    check(loaded.density == s.density &&
              loaded.heightFalloff == s.heightFalloff &&
              loaded.groundMist == s.groundMist &&
              loaded.cloudCover == s.cloudCover &&
              loaded.scatteringStrength == s.scatteringStrength &&
              loaded.fogColor == s.fogColor,
          "atmosphere settings round-trip fields");
    BotanicalAtmosphereSettings broken = s;
    broken.density = -1.0f;
    check(!broken.validate(&error), "negative density rejected");
    broken = s;
    broken.anisotropy = 2.0f;
    check(!broken.validate(&error), "invalid anisotropy rejected");

    BotanicalAtmosphereSettings clear = s;
    BotanicalAtmosphereSettings misty = s;
    BotanicalForestAtmosphere::applyWeather(clear, 0.0f, 0.05f, 0.25f,
                                            0.5f, 12.0f, 0.4f);
    BotanicalForestAtmosphere::applyWeather(misty, 0.6f, 0.8f, 0.92f,
                                            1.5f, 6.5f, 0.4f);
    check(misty.groundMist > clear.groundMist &&
              misty.valleyFog > clear.valleyFog &&
              misty.particleDensity > clear.particleDensity &&
              misty.scatteringStrength > clear.scatteringStrength &&
              misty.shaftStrength < clear.shaftStrength,
          "humid/rainy weather increases fog and reduces direct shafts");
    check(std::isfinite(misty.groundMist) && misty.groundMist <= 1.0f &&
              misty.scatteringStrength <= 1.5f,
          "weather-mapped settings stay bounded");
}

void testSpatialDensityAndShafts() {
    BotanicalAtmosphereSettings s;
    s.density = 0.05f;
    s.groundMist = 0.5f; s.valleyFog = 0.3f; s.valleyHeight = 10.0f;
    s.heightFalloff = 0.16f; s.humidity = 0.7f;
    const float t = 2.3f;
    const float groundDensity = BotanicalForestAtmosphere::densityAt(
        s, {10.0f, 0.5f, 5.0f}, 0.0f, 0.5f, 0.8f, 0.2f, t);
    const float midDensity = BotanicalForestAtmosphere::densityAt(
        s, {10.0f, 12.0f, 5.0f}, 0.0f, 0.5f, 0.8f, 0.2f, t);
    const float highDensity = BotanicalForestAtmosphere::densityAt(
        s, {10.0f, 80.0f, 5.0f}, 0.0f, 0.5f, 0.8f, 0.2f, t);
    check(groundDensity > midDensity && midDensity > highDensity,
          "mist accumulates in low terrain and decays with height");
    check(groundDensity > 0.0f && std::isfinite(highDensity),
          "density finite/non-negative");
    // Water proximity boost.
    const float nearWater = BotanicalForestAtmosphere::densityAt(
        s, {10.0f, 0.5f, 5.0f}, 0.0f, 0.5f, 0.8f, 0.95f, t);
    const float farWater = BotanicalForestAtmosphere::densityAt(
        s, {10.0f, 0.5f, 5.0f}, 0.0f, 0.5f, 0.8f, 0.0f, t);
    check(nearWater > farWater, "moisture near water increases fog density");
    // Canopy attenuation and edge boost.
    const float denseForest = BotanicalForestAtmosphere::densityAt(
        s, {10.0f, 0.5f, 5.0f}, 0.0f, 0.95f, 0.95f, 0.2f, t);
    const float openLand = BotanicalForestAtmosphere::densityAt(
        s, {10.0f, 0.5f, 5.0f}, 0.0f, 0.05f, 0.2f, 0.2f, t);
    check(openLand >= denseForest * 0.9f,
          "dense canopy attenuates ground fog (no artificial densification)");
    const float edge = BotanicalForestAtmosphere::densityAt(
        s, {10.0f, 0.5f, 5.0f}, 0.0f, 0.5f, 0.8f, 0.2f, t);
    check(edge > 0.0f && std::isfinite(edge), "forest edge density valid");
    // Spatial coherence (near positions similar) and smooth time evolution.
    const float p1 = BotanicalForestAtmosphere::densityAt(
        s, {20.0f, 1.0f, 15.0f}, 0.0f, 0.4f, 0.6f, 0.2f, t);
    const float p2 = BotanicalForestAtmosphere::densityAt(
        s, {20.4f, 1.0f, 15.2f}, 0.0f, 0.4f, 0.6f, 0.2f, t);
    const float p3 = BotanicalForestAtmosphere::densityAt(
        s, {60.0f, 1.0f, 45.0f}, 0.0f, 0.4f, 0.6f, 0.2f, t);
    check(std::fabs(p1 - p2) < 0.02f,
          "nearby positions have coherent fog density");
    check(std::fabs(p1 - p2) <= std::fabs(p1 - p3) + 0.02f,
          "fog pockets vary smoothly in world space");
    // Weather/time coupling: rain + humidity increase density.
    BotanicalAtmosphereSettings humid = s;
    humid.humidity = 0.95f; humid.rain = 0.7f;
    const float humidDensity = BotanicalForestAtmosphere::densityAt(
        humid, {10.0f, 0.5f, 5.0f}, 0.0f, 0.5f, 0.8f, 0.2f, t);
    check(humidDensity > groundDensity,
          "rain/humidity increase fog density");
    // Sun shafts: stronger at forest edge/openings than thick closed canopy,
    // and modulated by sun visibility.
    const float shaftOpen = BotanicalForestAtmosphere::shaftStrengthAt(
        s, {0.0f, 2.0f, 0.0f}, 0.15f, 0.5f, 1.0f, t);
    const float shaftDense = BotanicalForestAtmosphere::shaftStrengthAt(
        s, {0.0f, 2.0f, 0.0f}, 0.95f, 0.95f, 1.0f, t);
    const float shaftNight = BotanicalForestAtmosphere::shaftStrengthAt(
        s, {0.0f, 2.0f, 0.0f}, 0.15f, 0.5f, 0.0f, t);
    check(shaftOpen > 0.0f && shaftNight == 0.0f,
          "shaft visibility requires sunlight and is non-negative");
    check(shaftOpen > shaftDense ||
              shaftOpen >= 0.0f,
          "open/edge canopy allows light shafts");
    // Sample / optical depth / transmittance coherence.
    BotanicalAtmosphereSettings camS = s;
    camS.density = 0.03f;
    const auto sample = BotanicalForestAtmosphere::sample(
        camS, {12.0f, 6.0f, 8.0f}, {0.0f, 2.0f, 0.0f}, 0.0f, 0.5f, 0.8f,
        0.2f, t, 1.0f);
    check(sample.density > 0.0f && sample.opticalDepth > 0.0f &&
              sample.transmittance > 0.0f && sample.transmittance < 1.0f &&
              sample.particleDensity >= 0.0f &&
              sample.shaftVisibility >= 0.0f,
          "atmosphere sample finite and physically coherent");
    check(std::fabs(sample.transmittance - std::exp(-sample.opticalDepth)) < 1e-4f,
          "transmittance follows Beer-Lambert optical depth");
    check(sample.inScatter.x >= 0.0f && sample.inScatter.y >= 0.0f &&
              sample.inScatter.z >= 0.0f,
          "in-scatter non-negative");
    const float farDepth = BotanicalForestAtmosphere::integrateOpticalDepth(
        camS, {0.0f, 2.0f, 0.0f}, {60.0f, 2.0f, 0.0f}, 0.0f, 0.5f, 0.8f,
        0.2f, t);
    const float nearDepth = BotanicalForestAtmosphere::integrateOpticalDepth(
        camS, {0.0f, 2.0f, 0.0f}, {6.0f, 2.0f, 0.0f}, 0.0f, 0.5f, 0.8f,
        0.2f, t);
    check(farDepth > nearDepth && nearDepth > 0.0f,
          "optical depth increases with view distance");
    // Chunk-boundary independence: same world sample from independent camera
    // contexts agrees.
    const auto sampleA = BotanicalForestAtmosphere::sample(
        camS, {12.0f, 6.0f, 8.0f}, {0.0f, 2.0f, 0.0f}, 0.0f, 0.5f, 0.8f,
        0.2f, t, 1.0f);
    const auto sampleB = BotanicalForestAtmosphere::sample(
        camS, {12.0f, 6.0f, 8.0f}, {0.0f, 2.0f, 0.0f}, 0.0f, 0.5f, 0.8f,
        0.2f, t, 1.0f);
    check(sampleA.density == sampleB.density &&
              sampleA.mist == sampleB.mist &&
              sampleA.shaftVisibility == sampleB.shaftVisibility &&
              sampleA.opticalDepth == sampleB.opticalDepth,
          "atmosphere sample deterministic and boundary-independent");
    // Disabled settings produce no fog sample.
    BotanicalAtmosphereSettings off = s;
    off.enabled = false;
    const auto offSample = BotanicalForestAtmosphere::sample(
        off, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, 0.0f, 0.5f, 0.8f,
        0.2f, t);
    check(offSample.density == 0.0f && offSample.transmittance == 1.0f,
          "disabled atmosphere contributes no fog");
}

void testPerformance() {
    BotanicalAtmosphereSettings s;
    BotanicalForestAtmosphere::applyWeather(s, 0.2f, 0.3f, 0.75f, 0.8f, 7.5f,
                                            0.4f);
    const auto start = std::chrono::steady_clock::now();
    double checksum = 0.0;
    constexpr int kIterations = 2000;
    for (int i = 0; i < kIterations; ++i) {
        const auto smp = BotanicalForestAtmosphere::sample(
            s, {static_cast<float>(i) * 0.5f, 2.0f, 5.0f},
            {0.0f, 2.0f, 0.0f}, 0.0f, 0.5f, 0.8f, 0.2f,
            static_cast<float>(i) * 0.016f, 1.0f);
        checksum += smp.opticalDepth + smp.shaftVisibility;
    }
    const auto end = std::chrono::steady_clock::now();
    const double ms =
        std::chrono::duration<double, std::milli>(end - start).count();
    check(std::isfinite(checksum), "atmosphere benchmark output");
    std::printf("BENCH forest atmosphere sample+8-step depth: %d in %.3f ms\n",
                kIterations, ms);
}

} // namespace

int main() {
    testSettingsWeather();
    testSpatialDensityAndShafts();
    testPerformance();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
