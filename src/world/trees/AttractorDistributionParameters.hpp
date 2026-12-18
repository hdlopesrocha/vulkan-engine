#pragma once

#include "src/world/trees/AttractorMask.hpp"
#include "src/world/trees/TreeNoiseParameters.hpp"

namespace tree {

// Configuration for the extended AttractorField sampling pipeline. The legacy
// Volume/Shell defaults keep the historical rejection-sampling path untouched;
// all new controls are opt-in.
struct AttractorDistributionParameters {
    // Blue-noise / Poisson disk.
    bool deriveMinimumSeparation = true;
    float minimumSeparation = 0.08f;
    int blueNoiseAttempts = 24;

    // Stratified 3D cells.
    int stratifiedCells = 4;
    float stratifiedJitter = 0.85f;

    // Clustered distribution.
    int clusterCount = 8;
    float clusterRadius = 0.25f;
    float clusterDensity = 0.6f;
    float clusterVariation = 0.3f;

    // Hybrid distribution weights (non-negative; normalized internally).
    float hybridVolume = 0.0f;
    float hybridShell = 0.0f;
    float hybridUniformRandom = 0.0f;
    float hybridBlueNoise = 0.0f;
    float hybridStratified = 0.0f;
    float hybridPerlin = 0.0f;
    float hybridFbm = 0.0f;
    float hybridClustered = 0.0f;

    // Separate density modulation stage. Perlin/Fbm distributions enable this
    // stage automatically with the matching noise type when the selected type
    // is None.
    bool densityModulationEnabled = false;
    TreeNoiseParameters densityNoise;
    float densityNormalizationStrength = 1.0f;
    bool normalizeDensity = true;

    // Budget: fixed candidate budget when targetAcceptedCount is false;
    // target accepted attractor count when true. A zero explicit value uses
    // TreeParameters::attractorCount (candidate budget) or that count as target.
    bool targetAcceptedCount = false;
    int targetAccepted = 0;
    int candidateBudget = 0;

    // Position displacement (independent from density acceptance).
    TreeNoiseParameters displacementNoise;
    float displacementAmplitude = 0.0f;
    bool independentDisplacementChannels = false;
    float secondaryDisplacementFrequency = 0.0f;

    AttractorMask mask;

    bool operator==(const AttractorDistributionParameters&) const = default;
};

} // namespace tree
