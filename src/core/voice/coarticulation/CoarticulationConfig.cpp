#include "src/core/voice/coarticulation/CoarticulationConfig.hpp"

#include <algorithm>
#include <cmath>

namespace {
float clampFinite(float value, float lo, float hi, float fallback) {
    if (!std::isfinite(value)) return fallback;
    return std::clamp(value, lo, hi);
}
}  // namespace

void CoarticulationConfig::sanitize() {
    if (lookaheadPhonemes < 1u) lookaheadPhonemes = 1u;
    if (lookaheadPhonemes > 3u) lookaheadPhonemes = 3u;
    anticipatoryStrength =
        clampFinite(anticipatoryStrength, 0.0f, 0.6f, 0.24f);
    carryoverStrength = clampFinite(carryoverStrength, 0.0f, 0.6f, 0.16f);
    vowelToVowelStrength =
        clampFinite(vowelToVowelStrength, 0.0f, 0.4f, 0.10f);
    consonantAdjustStrength =
        clampFinite(consonantAdjustStrength, 0.0f, 0.4f, 0.16f);
    wordBoundaryScale =
        clampFinite(wordBoundaryScale, 0.2f, 1.0f, 0.72f);
    nasalSpreadStrength =
        clampFinite(nasalSpreadStrength, 0.0f, 0.8f, 0.35f);
    vowelTransitionScale =
        clampFinite(vowelTransitionScale, 0.4f, 2.0f, 1.12f);
    obstruentFormantScale =
        clampFinite(obstruentFormantScale, 0.3f, 1.5f, 0.68f);
    obstruentNoiseScale =
        clampFinite(obstruentNoiseScale, 0.25f, 1.2f, 0.52f);
}

bool CoarticulationConfig::valid(std::string* error) const {
    if (lookaheadPhonemes < 1u || lookaheadPhonemes > 3u) {
        if (error) *error = "lookaheadPhonemes outside [1, 3]";
        return false;
    }
    auto in = [](float v, float lo, float hi) {
        return std::isfinite(v) && v >= lo && v <= hi;
    };
    if (!in(anticipatoryStrength, 0.0f, 0.6f) ||
        !in(carryoverStrength, 0.0f, 0.6f) ||
        !in(vowelToVowelStrength, 0.0f, 0.4f) ||
        !in(consonantAdjustStrength, 0.0f, 0.4f) ||
        !in(wordBoundaryScale, 0.2f, 1.0f) ||
        !in(nasalSpreadStrength, 0.0f, 0.8f) ||
        !in(vowelTransitionScale, 0.4f, 2.0f) ||
        !in(obstruentFormantScale, 0.3f, 1.5f) ||
        !in(obstruentNoiseScale, 0.25f, 1.2f)) {
        if (error) *error = "coarticulation parameter out of range";
        return false;
    }
    return true;
}
