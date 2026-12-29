#pragma once

#include <cstdint>

#include "src/core/character/DentalToothId.hpp"

// Persisted dentition configuration. Defaults to a complete adult permanent
// dentition (32 teeth including third molars). Missing configuration in old
// documents loads these neutral defaults. Third molars can be absent without
// breaking the arch; individual teeth can be hidden through visibleTeethMask.
struct CharacterDentalProfile {
    bool permanentDentition = true;
    bool primaryDentition = false;
    bool thirdMolarsPresent = true;
    uint32_t visibleTeethMask = 0xFFFFFFFFu;
    float archWidthScale = 1.0f;        // 0.85 .. 1.15
    float toothSizeScale = 1.0f;        // 0.85 .. 1.15
    float spacingScale = 1.0f;          // 0.90 .. 1.10
    float rotationVariationDeg = 0.0f;  // 0 .. 12 degrees
    float overjetMm = 2.0f;             // 0 .. 6 mm
    float overbiteMm = 2.0f;            // 0 .. 5 mm
    uint32_t variationSeed = 1u;

    void sanitize();
    bool valid() const;
    bool toothVisible(DentalToothId tooth) const;
    bool thirdMolarPresent(DentalToothId tooth) const;
};
