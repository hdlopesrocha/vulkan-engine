#pragma once

#include <cstdint>

#include "src/world/environment/GeologicalClass.hpp"
#include "src/world/environment/SoilClass.hpp"

// Surface geology/soil exposure produced by an optional geological history
// provider. It overrides the default analytic terrain classification with
// actual exposed strata/deposit metadata for the current surface.
struct GeologicalExposureSample {
    bool valid = false;
    GeologicalClass geologicalClass = GeologicalClass::Unknown;
    SoilClass soilClass = SoilClass::Bedrock;
    float rockExposure = 0.0f;
    float rockHardness = 0.5f;
    float soilDepthMeters = 0.0f;
    std::uint8_t geologicalLayerId = 0u;
};
