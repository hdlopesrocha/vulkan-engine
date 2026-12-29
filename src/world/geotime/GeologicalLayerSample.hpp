#pragma once

#include <cstdint>
#include <string>

#include "src/world/environment/GeologicalClass.hpp"
#include "src/world/geotime/GeologicalDepositType.hpp"
#include "src/world/geotime/GeologicalRockProperties.hpp"

// One layer intersected by a vertical geological column at (x,z).
struct GeologicalLayerSample {
    bool exposedAtSurface = false;
    std::uint32_t layerId = 0u;
    std::string name;
    std::string sourceEventId;
    GeologicalDepositType depositType = GeologicalDepositType::InitialSubstrate;
    GeologicalClass material = GeologicalClass::Sedimentary;
    GeologicalRockProperties rockProperties;
    double depositionAgeMa = 0.0;
    float topElevationMeters = 0.0f;
    float bottomElevationMeters = 0.0f;
    float thicknessMeters = 0.0f;
    float initialThicknessMeters = 0.0f;
    float compactionFactor = 1.0f;
    float dipDegrees = 0.0f;
    float strikeDegrees = 0.0f;
    float resistance = 0.65f;
    bool unconformityBelow = false;
    bool eroded = false;
};
