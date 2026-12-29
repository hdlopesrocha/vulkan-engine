#pragma once

#include <cstdint>

#include "src/world/environment/GeologicalClass.hpp"

// Dynamic hydrological landscape outputs exposed to existing environmental,
// surface-formation and ecosystem systems. All values are bounded
// deterministic procedural approximations.
struct HydrologicalLandscapeSample {
    bool valid = false;
    bool wetland = false;
    bool floodplain = false;
    bool delta = false;
    bool channel = false;
    float surfaceMoisture = 0.0f;
    float groundwaterDepthMeters = 0.0f;
    float waterTableElevationMeters = 0.0f;
    float saturatedSoil = 0.0f;
    float seasonalWaterTableOffsetMeters = 0.0f;
    float wetlandSuitability = 0.0f;
    float floodExtent = 0.0f;
    float floodDepthMeters = 0.0f;
    float floodFrequency = 0.0f;
    float floodplainSoil = 0.0f;
    float alluvialThicknessMeters = 0.0f;
    float sedimentDepositionMeters = 0.0f;
    float pointBarDepositionMeters = 0.0f;
    float deltaThicknessMeters = 0.0f;
    float leveeHeightMeters = 0.0f;
    float soilFertilityBoost = 0.0f;
    float erosionSusceptibility = 0.0f;
    float channelProximity = 0.0f;
    float channelWidthMeters = 0.0f;
    float bankErosion = 0.0f;
    float waterRetention = 0.0f;
    float drainage = 0.0f;
    float lakeDepthMeters = 0.0f;
    float deltaProgradationMeters = 0.0f;
    float gravelFraction = 0.0f;
    float sandFraction = 0.0f;
    float siltFraction = 0.0f;
    float clayFraction = 0.0f;
    GeologicalClass provenanceClass = GeologicalClass::Unknown;
    std::uint8_t provenanceLayerId = 0u;
    float provenanceResistance = 0.55f;
};
