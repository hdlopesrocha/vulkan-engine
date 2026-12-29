#pragma once

#include <cstdint>

#include "src/world/environment/GeologicalClass.hpp"
#include "src/world/geotime/GeologicalDepositType.hpp"
#include "src/world/geotime/GeologicalRockProperties.hpp"

// Surface/point sample of the simulated geological state. Elevations and
// thicknesses are metres; sea level is tracked separately from terrain height.
// Values are deterministic approximations from the Phase 12 event simulation,
// not calibrated geophysical predictions.
struct GeologicalSample {
    bool valid = false;
    float elevationMeters = 0.0f;
    float initialElevationMeters = 0.0f;
    float tectonicUpliftMeters = 0.0f;
    float tectonicSubsidenceMeters = 0.0f;
    float foldingMeters = 0.0f;
    float faultDisplacementMeters = 0.0f;
    float erosionDepthMeters = 0.0f;
    float depositionHeightMeters = 0.0f;
    float hydraulicErosionMeters = 0.0f;
    float thermalErosionMeters = 0.0f;
    float weatheringDepthMeters = 0.0f;
    float riverIncisionMeters = 0.0f;
    float glacialErosionMeters = 0.0f;
    float glacialDepositionMeters = 0.0f;
    float moraineMeters = 0.0f;
    float glacierThicknessMeters = 0.0f;
    float glacierExtent = 0.0f;
    float coastalErosionMeters = 0.0f;
    float coastalDepositionMeters = 0.0f;
    float volcanicThicknessMeters = 0.0f;
    float foldDisplacementMeters = 0.0f;
    float fractureIntensity = 0.0f;
    float geologicalResistance = 0.65f;
    float erosionRateScale = 1.0f;
    float exposedRock = 0.0f;
    float rockHardness = 0.5f;
    float soilDepthMeters = 0.0f;
    float sedimentThicknessMeters = 0.0f;
    float totalDepositThicknessMeters = 0.0f;
    float seaLevelMeters = 0.0f;
    float waterDepthMeters = 0.0f;
    bool flooded = false;
    std::uint8_t surfaceLayerId = 0u;
    GeologicalDepositType surfaceDeposit = GeologicalDepositType::InitialSubstrate;
    GeologicalClass surfaceMaterial = GeologicalClass::Sedimentary;
    GeologicalRockProperties surfaceRockProperties;
    std::uint32_t layerCount = 0u;
};
