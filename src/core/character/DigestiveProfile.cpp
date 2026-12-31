#include "src/core/character/DigestiveProfile.hpp"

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

void DigestiveProfile::sanitize() {
    processPhase = wrapPhase(processPhase, 0.0f);
    processSpeed = clampFinite(processSpeed, 0.05f, 4.0f, 1.0f);
    detailLod = clampFinite(detailLod, 0.25f, 1.0f, 1.0f);
    distensionScale = clampFinite(distensionScale, 0.5f, 1.5f, 1.0f);
}

bool DigestiveProfile::valid() const {
    auto ok = [](float v, float lo, float hi) {
        return std::isfinite(v) && v >= lo && v <= hi;
    };
    return ok(processPhase, 0.0f, 1.0f) &&
           ok(processSpeed, 0.05f, 4.0f) &&
           ok(detailLod, 0.25f, 1.0f) &&
           ok(distensionScale, 0.5f, 1.5f);
}

bool DigestiveProfile::operator==(const DigestiveProfile& other) const {
    auto eq = [](float a, float b) { return std::abs(a - b) < 1.0e-4f; };
    return processAnimationEnabled == other.processAnimationEnabled &&
           oralStageEnabled == other.oralStageEnabled &&
           esophagealStageEnabled == other.esophagealStageEnabled &&
           gastricStageEnabled == other.gastricStageEnabled &&
           intestinalStageEnabled == other.intestinalStageEnabled &&
           colonicStageEnabled == other.colonicStageEnabled &&
           biliaryStageEnabled == other.biliaryStageEnabled &&
           eq(processSpeed, other.processSpeed) &&
           eq(processPhase, other.processPhase) &&
           eq(detailLod, other.detailLod) &&
           eq(distensionScale, other.distensionScale);
}
