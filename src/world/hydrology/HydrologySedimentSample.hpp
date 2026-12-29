#pragma once

#include <array>
#include <cstdint>

#include "src/world/environment/GeologicalClass.hpp"
#include "src/world/hydrology/HydrologySedimentGrain.hpp"

// Sediment transport/deposition sample including grain-size sorting and
// provenance inherited from the eroded source geology. Grain fractions sum to
// 1 when valid deposition/composition is available.
struct HydrologySedimentSample {
    bool valid = false;
    float concentration = 0.0f;
    float transportCapacity = 0.0f;
    float suspendedLoad = 0.0f;
    float depositionThicknessMeters = 0.0f;
    float erosionDepthMeters = 0.0f;
    float pointBarThicknessMeters = 0.0f;
    float floodDepositThicknessMeters = 0.0f;
    float deltaDepositThicknessMeters = 0.0f;
    float lakeDepositThicknessMeters = 0.0f;
    std::array<float, kHydrologySedimentGrainCount> grainFractions{};
    GeologicalClass provenanceClass = GeologicalClass::Unknown;
    std::uint8_t provenanceLayerId = 0u;
    float provenanceResistance = 0.55f;
};
