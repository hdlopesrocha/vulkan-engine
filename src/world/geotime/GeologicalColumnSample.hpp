#pragma once

#include <cstdint>
#include <vector>

#include "src/world/geotime/GeologicalLayerSample.hpp"
#include "src/world/geotime/GeologicalRockProperties.hpp"

// Vertical geological column sampled at world (x,z). Layers are ordered from
// the current surface downward (youngest/uppermost first). `bottomElevation`
// is the probe limit used for the sample; `substrateTopElevationMeters` marks
// the boundary between deposited cover and the original geological substrate.
struct GeologicalColumnSample {
    bool valid = false;
    float x = 0.0f;
    float z = 0.0f;
    float surfaceElevationMeters = 0.0f;
    float initialSurfaceElevationMeters = 0.0f;
    float waterLevelMeters = 0.0f;
    float seaLevelMeters = 0.0f;
    float waterDepthMeters = 0.0f;
    float substrateTopElevationMeters = 0.0f;
    float bottomElevationMeters = 0.0f;
    float totalDepositThicknessMeters = 0.0f;
    float currentSurfaceResistance = 0.65f;
    float weatheringDepthMeters = 0.0f;
    GeologicalDepositType currentSurfaceDeposit =
        GeologicalDepositType::InitialSubstrate;
    GeologicalClass currentSurfaceMaterial = GeologicalClass::Sedimentary;
    GeologicalRockProperties currentSurfaceRockProperties;
    std::uint8_t currentLayerId = 0u;
    std::vector<GeologicalLayerSample> layers;
};
