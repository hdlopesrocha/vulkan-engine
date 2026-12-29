#pragma once

#include <array>
#include <cstdint>

#include "src/world/environment/GeologicalClass.hpp"
#include "src/world/hydrology/HydrologySedimentGrain.hpp"

// Complete world-space sample of the dynamic hydrological landscape state.
struct HydrologyEvolutionSample {
    bool valid = false;
    float elevationMeters = 0.0f;
    float initialElevationMeters = 0.0f;
    bool channel = false;
    float channelWidthMeters = 0.0f;
    float channelDepthMeters = 0.0f;
    float channelMigrationMeters = 0.0f;
    float flowAccumulationMeters2 = 0.0f;
    std::uint8_t flowDirection = 0u;
    float dischargeProxy = 0.0f;
    float slope = 0.0f;
    float streamPower = 0.0f;
    float sedimentConcentration = 0.0f;
    float sedimentLoad = 0.0f;
    float erosionDepthMeters = 0.0f;
    float depositionHeightMeters = 0.0f;
    float pointBarThicknessMeters = 0.0f;
    float floodDepositThicknessMeters = 0.0f;
    float deltaDepositThicknessMeters = 0.0f;
    float lakeDepositThicknessMeters = 0.0f;
    float alluvialThicknessMeters = 0.0f;
    float floodExtent = 0.0f;
    float floodDepthMeters = 0.0f;
    float floodFrequency = 0.0f;
    float floodplainExtent = 0.0f;
    float floodplainSoil = 0.0f;
    float leveeHeightMeters = 0.0f;
    float groundwaterDepthMeters = 0.0f;
    float waterTableElevationMeters = 0.0f;
    float saturatedSoil = 0.0f;
    float seasonalWaterTableOffsetMeters = 0.0f;
    float wetlandSuitability = 0.0f;
    float soilMoisture = 0.0f;
    float waterRetention = 0.0f;
    float drainage = 0.0f;
    float lakeDepthMeters = 0.0f;
    float lakeWaterLevelMeters = 0.0f;
    float deltaThicknessMeters = 0.0f;
    float deltaProgradationMeters = 0.0f;
    bool lake = false;
    bool wetland = false;
    bool delta = false;
    bool floodplain = false;
    bool waterfall = false;
    std::uint32_t channelId = 0u;
    std::uint32_t lakeId = 0u;
    std::uint32_t deltaLobeId = 0u;
    std::array<float, kHydrologySedimentGrainCount> grainFractions{};
    GeologicalClass provenanceClass = GeologicalClass::Unknown;
    std::uint8_t provenanceLayerId = 0u;
    float provenanceResistance = 0.55f;
};
