#pragma once

#include <cstdint>

#include "src/world/geotime/GeologicalRockProperties.hpp"

// Geological lithology sample at a world point/elevation, including derived
// weathering/water/soil indicators for environment, hydrology, ecology and
// vegetation suitability consumers. Additive interface; no duplicate
// climate/hydrology/ecology simulation is introduced here.
struct GeologicalRockSample {
    bool valid = false;
    GeologicalRockProperties properties;
    std::uint8_t geologicalLayerId = 0u;
    float elevationMeters = 0.0f;
    float thicknessMeters = 0.0f;
    float soilDepthMeters = 0.0f;
    float weatheringPotential = 0.0f;
    float drainage = 0.75f;
    float waterRetention = 0.2f;
};
