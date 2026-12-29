#pragma once

#include "src/world/geotime/GeologicalState.hpp"

// Comparison summary between two geological states/ages (for example the
// initial state and a selected geological age, or two checkpoints).
struct GeologicalStateComparison {
    bool valid = false;
    double ageMaA = 0.0;
    double ageMaB = 0.0;
    double maxHeightDifferenceMeters = 0.0;
    double meanHeightDifferenceMeters = 0.0;
    double signedMeanHeightDifferenceMeters = 0.0;
    double maxErosionDifferenceMeters = 0.0;
    double maxGlacierDifferenceMeters = 0.0;
    double maxRiverIncisionDifferenceMeters = 0.0;
    double maxSoilDepthDifferenceMeters = 0.0;
    double meanResistanceDifference = 0.0;
    double seaLevelDifferenceMeters = 0.0;
    bool identicalStratigraphy = false;
    std::size_t layerCountA = 0;
    std::size_t layerCountB = 0;
};

GeologicalStateComparison compareGeologicalStates(
    const GeologicalState& a, const GeologicalState& b);
