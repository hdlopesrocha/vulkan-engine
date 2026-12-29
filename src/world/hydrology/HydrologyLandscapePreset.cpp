#include "src/world/hydrology/HydrologyLandscapePreset.hpp"

#include <cstring>

#include "src/world/hydrology/HydrologyEvolutionConfig.hpp"

const char* hydrologyLandscapePresetName(HydrologyLandscapePreset preset) {
    switch (preset) {
        case HydrologyLandscapePreset::MeanderingPlain:
            return "Meandering Plain";
        case HydrologyLandscapePreset::MountainValley:
            return "Mountain Valley";
        case HydrologyLandscapePreset::SedimentaryBasin:
            return "Sedimentary Basin";
        case HydrologyLandscapePreset::RiverDelta: return "River Delta";
        case HydrologyLandscapePreset::CoastalShelf: return "Coastal Shelf";
        case HydrologyLandscapePreset::AridCanyon: return "Arid Canyon";
        default: return "?";
    }
}

const char* hydrologyLandscapePresetKey(HydrologyLandscapePreset preset) {
    switch (preset) {
        case HydrologyLandscapePreset::MeanderingPlain:
            return "meandering-plain";
        case HydrologyLandscapePreset::MountainValley:
            return "mountain-valley";
        case HydrologyLandscapePreset::SedimentaryBasin:
            return "sedimentary-basin";
        case HydrologyLandscapePreset::RiverDelta: return "river-delta";
        case HydrologyLandscapePreset::CoastalShelf: return "coastal-shelf";
        case HydrologyLandscapePreset::AridCanyon: return "arid-canyon";
        default: return "meandering-plain";
    }
}

HydrologyLandscapePreset hydrologyLandscapePresetFromKey(const char* key) {
    if (!key) return HydrologyLandscapePreset::MeanderingPlain;
    for (int i = 0; i < static_cast<int>(kHydrologyLandscapePresetCount); ++i) {
        const auto preset = static_cast<HydrologyLandscapePreset>(i);
        if (std::strcmp(key, hydrologyLandscapePresetKey(preset)) == 0)
            return preset;
    }
    return HydrologyLandscapePreset::MeanderingPlain;
}

void applyHydrologyLandscapePreset(HydrologyEvolutionConfig& config,
                                   HydrologyLandscapePreset preset) {
    config.preset = preset;
    config.resolutionMeters = 64.0f;
    config.channelSampleSpacingMeters = 16.0f;
    config.simulationYears = 300.0;
    config.timeStepYears = 25.0;
    config.maxSteps = 16;
    config.riverMigration = true;
    config.migrationRate = 1.0f;
    config.migrationErosionIntensity = 1.0f;
    config.cutoffThresholdMeters = 16.0f;
    config.meanderCurvatureGain = 1.0f;
    config.erosionIntensity = 1.0f;
    config.rockResistanceScale = 1.0f;
    config.upliftRateMetersPerYear = 0.0f;
    config.waterfallSlopeThreshold = 0.30f;
    config.waterfallRetreatRate = 1.0f;
    config.sedimentTransport = 1.0f;
    config.sedimentDeposition = 1.0f;
    config.grainSizeSorting = true;
    config.floodFrequency = 0.5f;
    config.floodplainDeposition = 1.0f;
    config.leveeFormation = 0.6f;
    config.floodplainSoilFormation = 0.5f;
    config.seasonalFlooding = 0.35f;
    config.lakeEvolution = 1.0f;
    config.lakeSedimentFilling = 1.0f;
    config.wetlandFormation = 0.7f;
    config.groundwaterStrength = 1.0f;
    config.groundwaterDepthScale = 1.0f;
    config.deltaDevelopment = 1.0f;
    config.coastalRedistribution = 0.5f;
    config.channelCapacityScale = 1.0f;
    config.floodDepthScale = 1.0f;

    switch (preset) {
        case HydrologyLandscapePreset::MeanderingPlain:
            config.simulationYears = 400.0;
            config.migrationRate = 2.0f;
            config.migrationErosionIntensity = 1.3f;
            config.cutoffThresholdMeters = 24.0f;
            config.erosionIntensity = 0.8f;
            config.sedimentTransport = 1.2f;
            config.floodFrequency = 0.78f;
            config.floodplainDeposition = 1.4f;
            config.leveeFormation = 0.9f;
            config.lakeEvolution = 0.7f;
            config.wetlandFormation = 1.0f;
            config.deltaDevelopment = 0.7f;
            break;
        case HydrologyLandscapePreset::MountainValley:
            config.simulationYears = 500.0;
            config.migrationRate = 0.4f;
            config.erosionIntensity = 2.2f;
            config.rockResistanceScale = 1.4f;
            config.upliftRateMetersPerYear = 0.002f;
            config.waterfallSlopeThreshold = 0.20f;
            config.waterfallRetreatRate = 1.6f;
            config.sedimentTransport = 1.5f;
            config.floodFrequency = 0.35f;
            config.floodplainDeposition = 0.7f;
            config.lakeEvolution = 0.6f;
            config.wetlandFormation = 0.4f;
            config.deltaDevelopment = 0.4f;
            break;
        case HydrologyLandscapePreset::SedimentaryBasin:
            config.simulationYears = 800.0;
            config.migrationRate = 0.8f;
            config.erosionIntensity = 0.6f;
            config.sedimentTransport = 1.5f;
            config.sedimentDeposition = 1.5f;
            config.floodFrequency = 0.72f;
            config.floodplainDeposition = 1.8f;
            config.leveeFormation = 0.8f;
            config.lakeEvolution = 1.6f;
            config.lakeSedimentFilling = 1.5f;
            config.wetlandFormation = 1.5f;
            config.deltaDevelopment = 0.8f;
            break;
        case HydrologyLandscapePreset::RiverDelta:
            config.simulationYears = 600.0;
            config.migrationRate = 1.2f;
            config.erosionIntensity = 0.7f;
            config.sedimentTransport = 2.0f;
            config.sedimentDeposition = 1.5f;
            config.floodFrequency = 0.82f;
            config.floodplainDeposition = 1.5f;
            config.lakeEvolution = 0.8f;
            config.wetlandFormation = 1.3f;
            config.deltaDevelopment = 2.2f;
            config.coastalRedistribution = 0.9f;
            break;
        case HydrologyLandscapePreset::CoastalShelf:
            config.simulationYears = 500.0;
            config.migrationRate = 0.8f;
            config.erosionIntensity = 0.8f;
            config.sedimentTransport = 1.4f;
            config.floodFrequency = 0.9f;
            config.floodplainDeposition = 1.2f;
            config.lakeEvolution = 0.7f;
            config.wetlandFormation = 1.2f;
            config.deltaDevelopment = 1.8f;
            config.coastalRedistribution = 1.3f;
            break;
        case HydrologyLandscapePreset::AridCanyon:
            config.simulationYears = 450.0;
            config.migrationRate = 0.3f;
            config.erosionIntensity = 1.7f;
            config.rockResistanceScale = 1.2f;
            config.waterfallRetreatRate = 1.4f;
            config.sedimentTransport = 1.1f;
            config.floodFrequency = 0.18f;
            config.floodplainDeposition = 0.4f;
            config.leveeFormation = 0.25f;
            config.lakeEvolution = 0.2f;
            config.wetlandFormation = 0.2f;
            config.deltaDevelopment = 0.3f;
            break;
        default:
            break;
    }
    config.sanitize();
}
