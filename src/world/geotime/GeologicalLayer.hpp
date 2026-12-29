#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/world/environment/GeologicalClass.hpp"
#include "src/world/geotime/GeologicalDepositType.hpp"
#include "src/world/geotime/GeologicalRockType.hpp"

// One chronological geological layer. Layer 0 is the original substrate
// (infinite/initial geological foundation) and later layers are deposits from
// sedimentation, volcanism, glaciation, coastal processes or erosion solver
// deposition. thickness/initialThickness are row-major grids matching the
// parent GeologicalState grid. The original substrate/deposited/weathered/
// current-surface distinctions are preserved by layer origin, state
// weathering fields and the separate environmental surface formation field.
struct GeologicalLayer {
    std::uint32_t id = 0u;
    std::string name;
    std::string sourceEventId;
    GeologicalDepositType depositType = GeologicalDepositType::InitialSubstrate;
    GeologicalRockType rockType = GeologicalRockType::Metamorphic;
    GeologicalClass material = GeologicalClass::Sedimentary;
    double depositionTimeYears = 0.0;
    double depositionAgeMa = 0.0;
    float dipDegrees = 0.0f;
    float strikeDegrees = 0.0f;
    float compactionFactor = 1.0f;
    float resistance = 0.65f;
    bool unconformityBelow = false;
    std::vector<float> thickness;
    std::vector<float> initialThickness;
};
