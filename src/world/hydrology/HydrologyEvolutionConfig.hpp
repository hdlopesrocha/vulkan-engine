#pragma once

#include <cstdint>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/hydrology/HydrologyLandscapePreset.hpp"

// Scene-local deterministic dynamic hydrological landscape evolution config,
// serialized as terrainConfiguration.hydrologicalEvolution. Disabled by
// default for exact legacy/Phase 5 parity. It extends existing hydrology/
// erosion with river migration, flooding, sediment sorting/provenance, lakes,
// groundwater/wetlands, waterfalls and deltas; it is CPU preprocessing, not
// per-frame simulation.
struct HydrologyEvolutionConfig {
    bool enabled = false;
    std::uint32_t seed = 0x48594432u; // "HYD2"
    float resolutionMeters = 64.0f;
    float channelSampleSpacingMeters = 16.0f;
    double simulationYears = 200.0;
    double timeStepYears = 25.0;
    int maxSteps = 16;
    float seasonalFloodPhase = 0.0f;

    bool regionalUpdateEnabled = false;
    float regionMinX = -4096.0f;
    float regionMinZ = -4096.0f;
    float regionMaxX = 4096.0f;
    float regionMaxZ = 4096.0f;

    // River migration / meandering.
    bool riverMigration = true;
    float migrationRate = 1.0f;
    float migrationErosionIntensity = 1.0f;
    float cutoffThresholdMeters = 16.0f;
    float meanderCurvatureGain = 1.0f;

    // Incision / waterfalls / uplift.
    float erosionIntensity = 1.0f;
    float rockResistanceScale = 1.0f;
    float upliftRateMetersPerYear = 0.0f;
    float waterfallSlopeThreshold = 0.30f;
    float waterfallRetreatRate = 1.0f;
    bool useExistingErosionSolver = true;
    int erosionIterationsPerStep = 1;

    // Sediment transport / grain sorting.
    float sedimentTransport = 1.0f;
    float sedimentDeposition = 1.0f;
    bool grainSizeSorting = true;
    float grainSortingStrength = 1.0f;

    // Floodplain / natural flooding.
    float floodFrequency = 0.5f;
    float floodplainDeposition = 1.0f;
    float leveeFormation = 0.6f;
    float floodplainSoilFormation = 0.5f;
    float seasonalFlooding = 0.35f;
    float channelCapacityScale = 1.0f;
    float floodDepthScale = 1.0f;

    // Lakes / oxbows / wetlands / groundwater.
    float lakeEvolution = 1.0f;
    float lakeSedimentFilling = 1.0f;
    float wetlandFormation = 0.7f;
    float groundwaterStrength = 1.0f;
    float groundwaterDepthScale = 1.0f;
    float seasonalWaterTableAmplitude = 0.35f;

    // Deltas / coast.
    float deltaDevelopment = 1.0f;
    float coastalRedistribution = 0.5f;

    HydrologyLandscapePreset preset =
        HydrologyLandscapePreset::MeanderingPlain;

    void sanitize();
    int effectiveStepCount() const;
    double effectiveTimeStepYears() const;

    geojson::Value toJson() const;
    void fromJson(const geojson::Value& node);
};
