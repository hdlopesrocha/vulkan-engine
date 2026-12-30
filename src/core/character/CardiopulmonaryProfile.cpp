#include "src/core/character/CardiopulmonaryProfile.hpp"

#include <algorithm>
#include <cmath>

namespace {

float clampFinite(float v, float lo, float hi, float fallback) {
    if (!std::isfinite(v)) return fallback;
    return std::clamp(v, lo, hi);
}

float wrapPhase(float v, float fallback) {
    if (!std::isfinite(v)) return fallback;
    float f = v - std::floor(v);
    if (f < 0.0f) f += 1.0f;
    return f;
}

}  // namespace

void CardiopulmonaryProfile::sanitize() {
    cardiacPhaseOffset = wrapPhase(cardiacPhaseOffset, 0.0f);
    respiratoryPhaseOffset = wrapPhase(respiratoryPhaseOffset, 0.0f);
    cardiacContractionScale = clampFinite(cardiacContractionScale, 0.0f, 1.5f, 1.0f);
    respiratoryExpansionScale = clampFinite(respiratoryExpansionScale, 0.0f, 1.5f, 1.0f);
    valveExcursionScale = clampFinite(valveExcursionScale, 0.0f, 1.5f, 1.0f);
    flowSpeed = clampFinite(flowSpeed, 0.05f, 4.0f, 1.0f);
    flowPulseDensity = clampFinite(flowPulseDensity, 0.0f, 1.0f, 0.65f);
    alveolarLod = clampFinite(alveolarLod, 0.25f, 1.0f, 1.0f);
}

bool CardiopulmonaryProfile::valid() const {
    auto ok = [](float v, float lo, float hi) {
        return std::isfinite(v) && v >= lo && v <= hi;
    };
    return ok(cardiacPhaseOffset, 0.0f, 1.0f) &&
           ok(respiratoryPhaseOffset, 0.0f, 1.0f) &&
           ok(cardiacContractionScale, 0.0f, 1.5f) &&
           ok(respiratoryExpansionScale, 0.0f, 1.5f) &&
           ok(valveExcursionScale, 0.0f, 1.5f) &&
           ok(flowSpeed, 0.05f, 4.0f) &&
           ok(flowPulseDensity, 0.0f, 1.0f) &&
           ok(alveolarLod, 0.25f, 1.0f);
}

bool CardiopulmonaryProfile::operator==(
    const CardiopulmonaryProfile& other) const {
    auto eq = [](float a, float b) { return std::abs(a - b) < 1.0e-4f; };
    return cardiacAnimationEnabled == other.cardiacAnimationEnabled &&
           respiratoryAnimationEnabled == other.respiratoryAnimationEnabled &&
           circulationFlowEnabled == other.circulationFlowEnabled &&
           eq(cardiacPhaseOffset, other.cardiacPhaseOffset) &&
           eq(respiratoryPhaseOffset, other.respiratoryPhaseOffset) &&
           eq(cardiacContractionScale, other.cardiacContractionScale) &&
           eq(respiratoryExpansionScale, other.respiratoryExpansionScale) &&
           eq(valveExcursionScale, other.valveExcursionScale) &&
           eq(flowSpeed, other.flowSpeed) &&
           eq(flowPulseDensity, other.flowPulseDensity) &&
           eq(alveolarLod, other.alveolarLod);
}
