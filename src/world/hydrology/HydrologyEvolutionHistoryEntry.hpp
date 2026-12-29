#pragma once

#include <cstddef>

// Compact historical snapshot recorded once per simulation step for replay
// inspection and comparison. No complete grid copies are stored here.
struct HydrologyEvolutionHistoryEntry {
    int step = 0;
    double timeYears = 0.0;
    float floodAreaSquareMeters = 0.0f;
    float meanFloodDepthMeters = 0.0f;
    float wetlandAreaSquareMeters = 0.0f;
    float lakeAreaSquareMeters = 0.0f;
    float deltaAreaSquareMeters = 0.0f;
    float meanGroundwaterDepthMeters = 0.0f;
    float maxChannelMigrationMeters = 0.0f;
    float maxDeltaProgradationMeters = 0.0f;
    std::size_t activeChannelCount = 0u;
    std::size_t oxbowLakeCount = 0u;
    std::size_t activeWaterfallCount = 0u;
    float maxWaterfallRetreatMeters = 0.0f;
    double erodedVolumeMeters3 = 0.0;
    double depositedVolumeMeters3 = 0.0;
    double exportedVolumeMeters3 = 0.0;
    double balanceErrorMeters3 = 0.0;
};
