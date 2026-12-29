#pragma once

#include <cstddef>
#include <cstdint>

#include "src/core/character/DentalToothType.hpp"

// Stable identifiers for the 32 permanent adult teeth in the four dental
// quadrants (FDI-style 11-18, 21-28, 31-38, 41-48). Appended independently of
// CharacterBoneId; tooth primitives remain attached to Skull/maxilla or
// Mandible bone so articulation preserves occlusion.
enum class DentalToothId : uint32_t {
    UpperRightCentralIncisor = 0,
    UpperRightLateralIncisor,
    UpperRightCanine,
    UpperRightFirstPremolar,
    UpperRightSecondPremolar,
    UpperRightFirstMolar,
    UpperRightSecondMolar,
    UpperRightThirdMolar,
    UpperLeftCentralIncisor,
    UpperLeftLateralIncisor,
    UpperLeftCanine,
    UpperLeftFirstPremolar,
    UpperLeftSecondPremolar,
    UpperLeftFirstMolar,
    UpperLeftSecondMolar,
    UpperLeftThirdMolar,
    LowerLeftCentralIncisor,
    LowerLeftLateralIncisor,
    LowerLeftCanine,
    LowerLeftFirstPremolar,
    LowerLeftSecondPremolar,
    LowerLeftFirstMolar,
    LowerLeftSecondMolar,
    LowerLeftThirdMolar,
    LowerRightCentralIncisor,
    LowerRightLateralIncisor,
    LowerRightCanine,
    LowerRightFirstPremolar,
    LowerRightSecondPremolar,
    LowerRightFirstMolar,
    LowerRightSecondMolar,
    LowerRightThirdMolar,
    Count
};

inline constexpr size_t kDentalToothCount =
    static_cast<size_t>(DentalToothId::Count);

const char* dentalToothKey(DentalToothId tooth);
const char* dentalToothDisplayName(DentalToothId tooth);
bool dentalToothFromKey(const char* key, DentalToothId& out);
int dentalToothFdiNumber(DentalToothId tooth);
bool dentalToothIsUpper(DentalToothId tooth);
bool dentalToothIsLeft(DentalToothId tooth);
DentalToothType dentalToothType(DentalToothId tooth);

// Canonical order helper: quadrant 0 = upper right (viewer left), 1 = upper
// left, 2 = lower left, 3 = lower right; position 0 = central incisor .. 7 =
// third molar.
DentalToothId dentalToothAt(int quadrant, int position);
