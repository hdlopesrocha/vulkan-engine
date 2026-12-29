#include "src/core/character/CharacterDentalProfile.hpp"

#include <algorithm>
#include <cmath>

namespace {

float clampFinite(float value, float lo, float hi, float fallback) {
    return std::isfinite(value) ? std::clamp(value, lo, hi) : fallback;
}

}  // namespace

void CharacterDentalProfile::sanitize() {
    archWidthScale = clampFinite(archWidthScale, 0.85f, 1.15f, 1.0f);
    toothSizeScale = clampFinite(toothSizeScale, 0.85f, 1.15f, 1.0f);
    spacingScale = clampFinite(spacingScale, 0.90f, 1.10f, 1.0f);
    rotationVariationDeg =
        clampFinite(rotationVariationDeg, 0.0f, 12.0f, 0.0f);
    overjetMm = clampFinite(overjetMm, 0.0f, 6.0f, 2.0f);
    overbiteMm = clampFinite(overbiteMm, 0.0f, 5.0f, 2.0f);
    if (!permanentDentition && !primaryDentition) permanentDentition = true;
    if (variationSeed == 0u) variationSeed = 1u;
}

bool CharacterDentalProfile::valid() const {
    CharacterDentalProfile copy = *this;
    copy.sanitize();
    auto eq = [](float a, float b) {
        return std::abs(a - b) < 1.0e-5f;
    };
    return copy.permanentDentition == permanentDentition &&
           copy.primaryDentition == primaryDentition &&
           copy.thirdMolarsPresent == thirdMolarsPresent &&
           copy.visibleTeethMask == visibleTeethMask &&
           eq(copy.archWidthScale, archWidthScale) &&
           eq(copy.toothSizeScale, toothSizeScale) &&
           eq(copy.spacingScale, spacingScale) &&
           eq(copy.rotationVariationDeg, rotationVariationDeg) &&
           eq(copy.overjetMm, overjetMm) &&
           eq(copy.overbiteMm, overbiteMm) &&
           copy.variationSeed == variationSeed;
}

bool CharacterDentalProfile::thirdMolarPresent(DentalToothId tooth) const {
    return thirdMolarsPresent &&
           dentalToothType(tooth) == DentalToothType::ThirdMolar;
}

bool CharacterDentalProfile::toothVisible(DentalToothId tooth) const {
    const uint32_t bit = 1u << static_cast<uint32_t>(tooth);
    if ((visibleTeethMask & bit) == 0u) return false;
    if (!thirdMolarsPresent &&
        dentalToothType(tooth) == DentalToothType::ThirdMolar)
        return false;
    return permanentDentition || primaryDentition;
}
