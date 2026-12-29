// CPU contract test for Task 26 integrated climate, hydrology and
// environmental field foundation plus adapters to existing engine fields.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/botanical/BotanicalCommunityGenerator.hpp"
#include "src/world/botanical/BotanicalEnvironmentalField.hpp"
#include "src/world/botanical/BotanicalEnvironmentalSample.hpp"
#include "src/world/botanical/BotanicalEnvironmentalSettings.hpp"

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

void testSettingsAndField() {
    BotanicalEnvironmentalSettings s;
    std::string error;
    check(s.validate(&error), "environment settings validate: " + error);
    const std::string json = documentJsonString(s.toJson());
    BotanicalEnvironmentalSettings loaded;
    check(loaded.fromJson(documentJsonParseOrNull(json), &error),
          "environment settings JSON round-trip: " + error);
    check(loaded.sizeMeters == s.sizeMeters && loaded.seed == s.seed &&
              loaded.baseTemperatureC == s.baseTemperatureC &&
              loaded.basePrecipitationMm == s.basePrecipitationMm &&
              loaded.windSpeedMps == s.windSpeedMps &&
              loaded.seasonProgress == s.seasonProgress,
          "environment settings fields preserved");
    BotanicalEnvironmentalSettings broken = s;
    broken.sizeMeters = -1.0f;
    check(!broken.validate(&error), "invalid size rejected");
    broken = s;
    broken.baseSoilMoisture = 2.0f;
    check(!broken.validate(&error), "invalid moisture rejected");

    BotanicalEnvironmentalField field(s);
    BotanicalEnvironmentalField field2(s);
    const auto a = field.sample(123.5f, -456.25f);
    const auto b = field2.sample(123.5f, -456.25f);
    check(a.elevationMeters == b.elevationMeters &&
              a.temperatureC == b.temperatureC &&
              a.precipitationMmPerYear == b.precipitationMmPerYear &&
              a.soilMoisture == b.soilMoisture &&
              a.vegetationSuitability == b.vegetationSuitability &&
              a.runoff == b.runoff && a.waterProximity == b.waterProximity,
          "environmental field deterministic");
    check(std::isfinite(a.elevationMeters) && a.soilMoisture >= 0.0f &&
              a.soilMoisture <= 1.0f && a.runoff >= 0.0f &&
              a.waterProximity >= 0.0f && a.waterProximity <= 1.0f &&
              a.vegetationSuitability >= 0.0f &&
              a.vegetationSuitability <= 1.0f &&
              a.droughtStress >= 0.0f && a.droughtStress <= 1.0f &&
              a.surfaceWaterFraction >= 0.0f &&
              a.surfaceWaterFraction <= 1.0f,
          "environmental sample bounded and finite");
    // Continuity across space and sample-order independence.
    const auto near = field.sample(123.9f, -456.25f);
    const auto far = field.sample(2400.0f, 1700.0f);
    check(std::fabs(a.elevationMeters - near.elevationMeters) < 12.0f &&
              std::fabs(a.soilMoisture - near.soilMoisture) < 0.12f &&
              std::fabs(a.temperatureC - near.temperatureC) < 0.8f,
          "environmental fields spatially coherent");
    (void)far;
    // Sampling order/camera context does not change world values.
    const auto repeated = field.sample(123.5f, -456.25f);
    check(repeated.elevationMeters == a.elevationMeters &&
              repeated.soilMoisture == a.soilMoisture &&
              repeated.vegetationSuitability == a.vegetationSuitability,
          "world sample independent of evaluation order/context");

    // Landscape survey: hydrology/climate/vegetation coherence.
    float sumRunoff = 0.0f, sumMoisture = 0.0f, sumSuitability = 0.0f;
    float maxRunoff = 0.0f, maxWater = 0.0f;
    int wetPoints = 0, dryPoints = 0;
    float wetSuit = 0.0f, drySuit = 0.0f;
    int count = 0;
    for (int iz = 0; iz < 20; ++iz) {
        for (int ix = 0; ix < 20; ++ix) {
            const auto e = field.sample(static_cast<float>(ix) * 180.0f,
                                        static_cast<float>(iz) * 180.0f);
            sumRunoff += e.runoff;
            sumMoisture += e.soilMoisture;
            sumSuitability += e.vegetationSuitability;
            maxRunoff = std::max(maxRunoff, e.runoff);
            maxWater = std::max(maxWater, e.waterProximity);
            if (e.soilMoisture > 0.55f) {
                wetSuit += e.vegetationSuitability;
                ++wetPoints;
            } else if (e.soilMoisture < 0.25f) {
                drySuit += e.vegetationSuitability;
                ++dryPoints;
            }
            ++count;
            check(std::isfinite(e.temperatureC) &&
                      std::isfinite(e.precipitationMmPerYear) &&
                      std::isfinite(e.runoff) && e.temperatureC > -40.0f &&
                      e.temperatureC < 60.0f &&
                      e.precipitationMmPerYear >= 20.0f &&
                      e.precipitationMmPerYear <= 6000.0f,
                  "landscape climate/hydrology values finite and plausible");
        }
    }
    check(sumRunoff > 0.0f && sumMoisture > 0.0f && sumSuitability > 0.0f &&
              maxWater > 0.0f,
          "landscape survey produces runoff/moisture/suitability/water");
    check(wetPoints == 0 || dryPoints == 0 ||
              wetSuit / static_cast<float>(std::max(1, wetPoints)) >
                  drySuit / static_cast<float>(std::max(1, dryPoints)),
          "wetter sites support higher vegetation suitability than dry sites");
    // Weather intensity influences precipitation/runoff consistently.
    BotanicalEnvironmentalSettings wet = s;
    wet.weatherIntensity = 0.9f;
    BotanicalEnvironmentalSettings calm = s;
    calm.weatherIntensity = 0.1f;
    const BotanicalEnvironmentalField wetField(wet), calmField(calm);
    float wetPrecip = 0.0f, calmPrecip = 0.0f;
    for (int i = 0; i < 20; ++i) {
        wetPrecip += wetField.sample(static_cast<float>(i) * 350.0f, 500.0f)
                         .precipitationMmPerYear;
        calmPrecip += calmField.sample(static_cast<float>(i) * 350.0f, 500.0f)
                          .precipitationMmPerYear;
    }
    check(wetPrecip > calmPrecip,
          "higher weather intensity increases precipitation field");
    // Habitat sample conversion meets ecology module.
    const BotanicalHabitatSample habitat = field.habitatAt(500.0f, 600.0f);
    const BotanicalBiome biome =
        BotanicalCommunityGenerator::dominantBiome(habitat);
    check(static_cast<int>(biome) <
              static_cast<int>(BotanicalBiome::Count),
          "environment field maps into valid ecology habitat/biome");
    check(habitat.soilMoisture == field.sample(500.0f, 600.0f).soilMoisture &&
              habitat.temperatureC == field.sample(500.0f, 600.0f).temperatureC,
          "habitat conversion preserves climate/moisture fields");
}

void testExistingFieldAdapters() {
    EnvironmentFieldSample env;
    env.elevationMeters = 320.0f;
    env.slope = 0.22f;
    env.rockExposure = 0.30f;
    env.soilDepthMeters = 0.85f;
    env.moisture = 0.42f;
    env.climateAvailable = true;
    env.climate.temperatureC = 19.5f;
    env.climate.precipitationMmPerYear = 840.0f;
    env.climate.precipitationMmPerHour = 0.22f;
    env.climate.cloudCoverage = 0.35f;
    env.climate.solarExposure = 0.78f;
    env.climate.soilMoisture = 0.40f;
    env.climate.surfaceWetness = 0.20f;
    env.climate.rainfallRunoff = 0.18f;
    env.climate.snowmeltRunoff = 0.02f;
    env.hydrologyAvailable = true;
    env.hydrology.waterProximity = 0.55f;
    env.hydrology.hydrologyMoisture = 0.50f;
    env.hydrology.wetland = true;
    const auto adapted =
        BotanicalEnvironmentalField::fromEnvironmentField(env);
    check(std::fabs(adapted.temperatureC - 19.5f) < 1e-4f &&
              std::fabs(adapted.precipitationMmPerYear - 840.0f) < 1e-2f &&
              std::fabs(adapted.elevationMeters - 320.0f) < 1e-3f &&
              std::fabs(adapted.slope - 0.22f) < 1e-4f &&
              std::fabs(adapted.rockCoverage - 0.30f) < 1e-4f &&
              adapted.waterProximity >= 0.55f - 1e-4f &&
              adapted.surfaceWaterFraction > 0.2f,
          "EnvironmentFieldSample adapter preserves climate/hydrology/terrain");
    check(adapted.soilMoisture > env.moisture &&
              adapted.vegetationSuitability >= 0.0f &&
              adapted.vegetationSuitability <= 1.0f,
          "adapter integrates hydrology/soil moisture with suitability");
    const auto habitat =
        BotanicalEnvironmentalField::habitatFromEnvironmentField(env);
    check(habitat.temperatureC == adapted.temperatureC &&
              habitat.annualPrecipitationMm == adapted.precipitationMmPerYear &&
              habitat.soilMoisture == adapted.soilMoisture &&
              habitat.soilDepth == adapted.soilDepth,
          "habitat adapter preserves mapped climate/moisture/soil fields");
    // ClimateSample-only adapter.
    ClimateSample climate;
    climate.temperatureC = 16.0f;
    climate.precipitationMmPerYear = 1100.0f;
    climate.soilMoisture = 0.55f;
    climate.moistureAvailability = 0.6f;
    climate.surfaceWetness = 0.4f;
    climate.solarExposure = 0.65f;
    climate.relativeHumidity = 0.7f;
    climate.rainfallRunoff = 0.3f;
    const auto adaptedClimate =
        BotanicalEnvironmentalField::fromClimateSample(climate, 150.0f, 0.1f,
                                                       0.1f);
    check(adaptedClimate.temperatureC == 16.0f &&
              adaptedClimate.precipitationMmPerYear == 1100.0f &&
              adaptedClimate.soilMoisture == 0.55f &&
              adaptedClimate.runoff == 0.3f &&
              adaptedClimate.elevationMeters == 150.0f,
          "ClimateSample adapter preserves climate/runoff values");
    // World-generation sample adapter.
    WorldGenerationChunkSample chunk;
    chunk.elevationMeters = 220.0f;
    chunk.slope = 0.2f;
    chunk.temperatureC = 17.5f;
    chunk.precipitationMmPerYear = 760.0f;
    chunk.soilMoisture = 0.4f;
    chunk.organicMatter = 0.6f;
    chunk.waterProximity = 0.3f;
    chunk.forestSoilPotential = 0.7f;
    chunk.canopyCoverage = 0.5f;
    chunk.grassCoverage = 0.4f;
    chunk.waterBody = false;
    const auto adaptedChunk =
        BotanicalEnvironmentalField::fromWorldChunk(chunk);
    check(adaptedChunk.temperatureC == 17.5f &&
              adaptedChunk.precipitationMmPerYear == 760.0f &&
              adaptedChunk.soilMoisture == 0.4f &&
              adaptedChunk.waterProximity == 0.3f &&
              adaptedChunk.soilFertility == 0.6f &&
              adaptedChunk.runoff >= 0.0f,
          "WorldGenerationChunkSample adapter preserves fields");
}

void testPerformance() {
    const BotanicalEnvironmentalSettings s;
    const BotanicalEnvironmentalField field(s);
    const auto start = std::chrono::steady_clock::now();
    double checksum = 0.0;
    constexpr int kSamples = 4000;
    for (int i = 0; i < kSamples; ++i) {
        const auto e = field.sample(static_cast<float>(i) * 13.7f,
                                    static_cast<float>(i % 97) * 21.3f);
        checksum += e.soilMoisture + e.runoff + e.vegetationSuitability +
                    e.precipitationMmPerYear * 0.001f;
    }
    const auto end = std::chrono::steady_clock::now();
    const double ms =
        std::chrono::duration<double, std::milli>(end - start).count();
    check(std::isfinite(checksum), "environment benchmark output");
    std::printf("BENCH environmental field: %d samples in %.3f ms (%.1f us/sample)\n",
                kSamples, ms, ms * 1000.0 / kSamples);
}

} // namespace

int main() {
    testSettingsAndField();
    testExistingFieldAdapters();
    testPerformance();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
