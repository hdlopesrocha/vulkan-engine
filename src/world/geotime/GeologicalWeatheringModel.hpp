#pragma once

#include "src/world/geotime/GeologicalRockProperties.hpp"

// Practical deterministic weathering/rock-breakdown proxy. Slow geological
// weathering contributes to existing ErosionField/GeologicalState weathering
// fields; it is intentionally separate from real-time weather/rendering
// updates. Not an individual-mineral grain simulator.
class GeologicalWeatheringModel {
public:
    // All inputs normalized proxies: precipitation [0,1], temperature variation
    // normalized around temperate, wetDryCycles [0,1], slope [0,1], exposure
    // [0,1]. Returns potential [0,1].
    static float weatheringPotential(const GeologicalRockProperties& rock,
                                     float fractureIntensity,
                                     float precipitation,
                                     float temperatureVariation,
                                     float wetDryCycles, float slope,
                                     float exposure);
    // Fraction of weathered material released as loose sediment [0,1].
    static float sedimentReleaseFraction(const GeologicalRockProperties& rock,
                                         float weathering);
    // Resulting relative soil depth proxy [0,1].
    static float soilFormationFraction(const GeologicalRockProperties& rock,
                                       float weathering,
                                       float waterRetention);
};
