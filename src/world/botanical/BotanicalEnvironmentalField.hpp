#pragma once

#include "src/world/botanical/BotanicalClimateWeights.hpp"
#include "src/world/botanical/BotanicalEnvironmentalRegionSummary.hpp"
#include "src/world/botanical/BotanicalEnvironmentalSample.hpp"
#include "src/world/botanical/BotanicalEnvironmentalSettings.hpp"
#include "src/world/climate/ClimateSample.hpp"
#include "src/world/environment/EnvironmentFieldSample.hpp"
#include "src/world/worldgen/WorldGenerationChunkSample.hpp"

// Integrated environmental foundation for botanical systems. Adapters consume
// existing EnvironmentalField/ClimateField/world-generation sample structures
// (no duplicate climate/hydrology/weather models) and a deterministic fallback
// field supplies coherent elevation/temperature/precipitation/evaporation/
// humidity/runoff/flow/watershed/surface-water/soil-moisture/vegetation
// suitability when a standalone world sample is needed.
class BotanicalEnvironmentalField {
public:
    BotanicalEnvironmentalField() = default;
    explicit BotanicalEnvironmentalField(
        const BotanicalEnvironmentalSettings& settings);

    const BotanicalEnvironmentalSettings& settings() const { return settings_; }

    // Mean annual climate/terrain query (uses settings().seasonProgress).
    BotanicalEnvironmentalSample sample(float x, float z) const;
    // Deterministic seasonal evaluation without day-by-day simulation.
    // seasonProgress is an annual phase in [0,1) (0.5 = local summer peak).
    BotanicalEnvironmentalSample sampleAtSeason(float x, float z,
                                                float seasonProgress) const;
    // Convenience day-of-year query; dayOfYear is wrapped modulo 365.
    BotanicalEnvironmentalSample sampleAtTime(float x, float z,
                                              float dayOfYear) const;
    BotanicalHabitatSample habitatAt(float x, float z) const;
    float elevationAt(float x, float z) const;

    // Continuous climate-zone membership and regional hierarchical summary.
    static BotanicalClimateWeights climateWeights(
        const BotanicalEnvironmentalSample& sample);
    BotanicalEnvironmentalRegionSummary summarizeRegion(
        float minX, float minZ, float maxX, float maxZ, int samplesPerAxis = 9,
        float seasonProgress = 0.35f) const;

    static BotanicalEnvironmentalSample fromEnvironmentField(
        const EnvironmentFieldSample& sample);
    static BotanicalEnvironmentalSample fromClimateSample(
        const ClimateSample& climate, float elevationMeters, float slope,
        float rockCoverage);
    static BotanicalEnvironmentalSample fromWorldChunk(
        const WorldGenerationChunkSample& sample);
    static BotanicalHabitatSample habitatFromEnvironmentField(
        const EnvironmentFieldSample& sample);
    static BotanicalHabitatSample habitatFromWorldChunk(
        const WorldGenerationChunkSample& sample);

private:
    void assignWaterFallback(BotanicalEnvironmentalSample& out,
                             const BotanicalEnvironmentalSettings& s,
                             float aboveWater, float localNoise,
                             float riverFraction, float season,
                             float wetCos) const;

    BotanicalEnvironmentalSettings settings_;
};
