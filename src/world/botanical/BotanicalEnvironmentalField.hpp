#pragma once

#include "src/world/botanical/BotanicalEnvironmentalSample.hpp"
#include "src/world/botanical/BotanicalEnvironmentalSettings.hpp"
#include "src/world/climate/ClimateSample.hpp"
#include "src/world/environment/EnvironmentFieldSample.hpp"
#include "src/world/worldgen/WorldGenerationChunkSample.hpp"

// Integrated environmental foundation for botanical systems. Adapters consume
// existing EnvironmentalField/ClimateField/world-generation sample structures
// (no duplicate climate/hydrology/weather models) and a deterministic fallback
// field supplies coherent elevation/temperature/precipitation/runoff/surface
// water/soil moisture/vegetation suitability when a standalone world sample is
// needed.
class BotanicalEnvironmentalField {
public:
    BotanicalEnvironmentalField() = default;
    explicit BotanicalEnvironmentalField(
        const BotanicalEnvironmentalSettings& settings);

    const BotanicalEnvironmentalSettings& settings() const { return settings_; }

    BotanicalEnvironmentalSample sample(float x, float z) const;
    BotanicalHabitatSample habitatAt(float x, float z) const;
    float elevationAt(float x, float z) const;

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
    BotanicalEnvironmentalSettings settings_;
};
