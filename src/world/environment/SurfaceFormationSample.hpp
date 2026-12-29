#pragma once

#include <array>
#include <cstdint>

#include "src/world/environment/SurfaceSubstrate.hpp"

// World-space surface formation sample (soil/material/exposure composition).
// Values are bounded procedural approximations; materialWeights sum to 1 when
// valid. They are generation/debug hints and do not replace material shading.
struct SurfaceFormationSample {
    bool valid = false;
    float elevationMeters = 0.0f;
    float slope = 0.0f;
    float exposedRock = 0.0f;
    float soilDepthMeters = 0.0f;
    float soilFertility = 0.0f;
    float moisture = 0.0f;
    float wetness = 0.0f;
    float organicMatter = 0.0f;
    float alluvium = 0.0f;
    float sand = 0.0f;
    float gravel = 0.0f;
    float clay = 0.0f;
    float loam = 0.0f;
    float forestSoilPotential = 0.0f;
    float erosionDepthMeters = 0.0f;
    float depositionHeightMeters = 0.0f;
    SurfaceSubstrate substrate = SurfaceSubstrate::Bedrock;
    std::array<float, kSurfaceSubstrateCount> materialWeights{};
};
