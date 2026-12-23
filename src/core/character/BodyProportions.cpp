#include "src/core/character/BodyProportions.hpp"

#include <algorithm>
#include <cmath>

namespace {

float clampFinite(float value, float lo, float hi, float fallback) {
    if (!std::isfinite(value)) return fallback;
    return std::clamp(value, lo, hi);
}

float clampSigned(float value) {
    if (!std::isfinite(value)) return 0.0f;
    return std::clamp(value, -1.0f, 1.0f);
}

}  // namespace

void BodyProportions::sanitize() {
    height = clampFinite(height, 1.35f, 2.15f, 1.75f);
    shoulderWidth = clampFinite(shoulderWidth, 0.28f, 0.58f, 0.41f);
    chestWidth = clampFinite(chestWidth, 0.20f, 0.48f, 0.30f);
    chestDepth = clampFinite(chestDepth, 0.14f, 0.36f, 0.21f);
    waistWidth = clampFinite(waistWidth, 0.18f, 0.52f, 0.27f);
    waistDepth = clampFinite(waistDepth, 0.13f, 0.42f, 0.19f);
    hipWidth = clampFinite(hipWidth, 0.22f, 0.52f, 0.32f);
    hipDepth = clampFinite(hipDepth, 0.15f, 0.36f, 0.22f);
    armLengthScale = clampFinite(armLengthScale, 0.72f, 1.32f, 1.0f);
    legLengthScale = clampFinite(legLengthScale, 0.75f, 1.28f, 1.0f);
    upperArmScale = clampFinite(upperArmScale, 0.75f, 1.30f, 1.0f);
    forearmScale = clampFinite(forearmScale, 0.75f, 1.30f, 1.0f);
    thighScale = clampFinite(thighScale, 0.75f, 1.28f, 1.0f);
    calfScale = clampFinite(calfScale, 0.75f, 1.28f, 1.0f);
    muscleVolumeScale = clampFinite(muscleVolumeScale, 0.45f, 1.85f, 1.0f);
    shoulderHeightAsymmetry = clampSigned(shoulderHeightAsymmetry);
    armLengthAsymmetry = clampSigned(armLengthAsymmetry);
    legLengthAsymmetry = clampSigned(legLengthAsymmetry);
    muscleVolumeAsymmetry = clampSigned(muscleVolumeAsymmetry);
    facialAsymmetry = clampSigned(facialAsymmetry);
    naturalAsymmetry = clampSigned(naturalAsymmetry);
    if (static_cast<uint32_t>(bodyType) >= kBodyTypePresetCount)
        bodyType = BodyTypePreset::Average;
}

bool BodyProportions::valid() const {
    BodyProportions copy = *this;
    copy.sanitize();
    auto eq = [](float a, float b) { return std::abs(a - b) < 1.0e-5f; };
    return eq(copy.height, height) && eq(copy.shoulderWidth, shoulderWidth) &&
           eq(copy.chestWidth, chestWidth) && eq(copy.chestDepth, chestDepth) &&
           eq(copy.waistWidth, waistWidth) && eq(copy.waistDepth, waistDepth) &&
           eq(copy.hipWidth, hipWidth) && eq(copy.hipDepth, hipDepth) &&
           eq(copy.armLengthScale, armLengthScale) &&
           eq(copy.legLengthScale, legLengthScale) &&
           eq(copy.upperArmScale, upperArmScale) &&
           eq(copy.forearmScale, forearmScale) &&
           eq(copy.thighScale, thighScale) && eq(copy.calfScale, calfScale) &&
           eq(copy.muscleVolumeScale, muscleVolumeScale) &&
           eq(copy.shoulderHeightAsymmetry, shoulderHeightAsymmetry) &&
           eq(copy.armLengthAsymmetry, armLengthAsymmetry) &&
           eq(copy.legLengthAsymmetry, legLengthAsymmetry) &&
           eq(copy.muscleVolumeAsymmetry, muscleVolumeAsymmetry) &&
           eq(copy.facialAsymmetry, facialAsymmetry) &&
           eq(copy.naturalAsymmetry, naturalAsymmetry) &&
           static_cast<uint32_t>(bodyType) < kBodyTypePresetCount;
}

void BodyProportions::applyBodyType(BodyTypePreset preset) {
    bodyType = preset;
    switch (preset) {
        case BodyTypePreset::VeryLean:
            shoulderWidth = 0.39f;
            chestWidth = 0.27f;
            chestDepth = 0.18f;
            waistWidth = 0.25f;
            waistDepth = 0.17f;
            hipWidth = 0.30f;
            hipDepth = 0.20f;
            muscleVolumeScale = 0.88f;
            break;
        case BodyTypePreset::Athletic:
            shoulderWidth = 0.44f;
            chestWidth = 0.32f;
            chestDepth = 0.225f;
            waistWidth = 0.26f;
            waistDepth = 0.185f;
            hipWidth = 0.31f;
            hipDepth = 0.215f;
            muscleVolumeScale = 1.22f;
            break;
        case BodyTypePreset::Muscular:
            shoulderWidth = 0.47f;
            chestWidth = 0.35f;
            chestDepth = 0.245f;
            waistWidth = 0.275f;
            waistDepth = 0.20f;
            hipWidth = 0.32f;
            hipDepth = 0.225f;
            muscleVolumeScale = 1.55f;
            break;
        case BodyTypePreset::Average:
            shoulderWidth = 0.41f;
            chestWidth = 0.30f;
            chestDepth = 0.21f;
            waistWidth = 0.27f;
            waistDepth = 0.19f;
            hipWidth = 0.32f;
            hipDepth = 0.22f;
            muscleVolumeScale = 1.0f;
            break;
        case BodyTypePreset::Overweight:
            shoulderWidth = 0.43f;
            chestWidth = 0.33f;
            chestDepth = 0.24f;
            waistWidth = 0.35f;
            waistDepth = 0.27f;
            hipWidth = 0.35f;
            hipDepth = 0.25f;
            muscleVolumeScale = 0.98f;
            break;
        case BodyTypePreset::Obese:
            shoulderWidth = 0.45f;
            chestWidth = 0.36f;
            chestDepth = 0.27f;
            waistWidth = 0.45f;
            waistDepth = 0.36f;
            hipWidth = 0.40f;
            hipDepth = 0.29f;
            muscleVolumeScale = 0.95f;
            break;
        case BodyTypePreset::NaturallyBroad:
            shoulderWidth = 0.46f;
            chestWidth = 0.34f;
            chestDepth = 0.23f;
            waistWidth = 0.29f;
            waistDepth = 0.20f;
            hipWidth = 0.33f;
            hipDepth = 0.225f;
            muscleVolumeScale = 1.10f;
            break;
        case BodyTypePreset::NaturallyNarrow:
            shoulderWidth = 0.36f;
            chestWidth = 0.265f;
            chestDepth = 0.185f;
            waistWidth = 0.245f;
            waistDepth = 0.17f;
            hipWidth = 0.295f;
            hipDepth = 0.20f;
            muscleVolumeScale = 0.90f;
            break;
        case BodyTypePreset::Count:
            break;
    }
    sanitize();
}

float BodyProportions::legLengthForSide(bool left) const {
    const float asym = 1.0f + (left ? 1.0f : -1.0f) * 0.18f * legLengthAsymmetry;
    return legLengthScale * clampFinite(asym, 0.65f, 1.35f, 1.0f);
}

float BodyProportions::armLengthForSide(bool left) const {
    const float asym = 1.0f + (left ? 1.0f : -1.0f) * 0.18f * armLengthAsymmetry;
    return armLengthScale * clampFinite(asym, 0.65f, 1.35f, 1.0f);
}

float BodyProportions::muscleVolumeForSide(bool left) const {
    const float asym = 1.0f + (left ? 1.0f : -1.0f) * 0.30f * muscleVolumeAsymmetry;
    return muscleVolumeScale * clampFinite(asym, 0.45f, 1.9f, 1.0f);
}

float BodyProportions::shoulderHeightOffsetForSide(bool left) const {
    const float sign = (left ? 1.0f : -1.0f) * shoulderHeightAsymmetry;
    // Positive asymmetry raises the left shoulder and lowers the right.
    return sign * 0.035f;
}
