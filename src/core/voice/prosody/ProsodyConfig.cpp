#include "src/core/voice/prosody/ProsodyConfig.hpp"

#include <algorithm>
#include <cmath>

namespace {
float clampFinite(float value, float lo, float hi, float fallback) {
    if (!std::isfinite(value)) return fallback;
    return std::clamp(value, lo, hi);
}
}  // namespace

void ProsodyConfig::sanitize() {
    const int styleIndex = static_cast<int>(style);
    if (styleIndex < 0 || styleIndex >= static_cast<int>(ProsodyStyle::Count))
        style = ProsodyStyle::Neutral;
    speakingRate = clampFinite(speakingRate, 0.5f, 2.0f, 1.0f);
    pitchRangeScale = clampFinite(pitchRangeScale, 0.25f, 2.0f, 1.0f);
    intensityScale = clampFinite(intensityScale, 0.0f, 2.0f, 1.0f);
    pauseScale = clampFinite(pauseScale, 0.0f, 2.0f, 1.0f);
    emphasis = clampFinite(emphasis, 0.0f, 1.0f, 0.0f);
    expressive.sanitize();
}

bool ProsodyConfig::valid(std::string* error) const {
    const int styleIndex = static_cast<int>(style);
    if (styleIndex < 0 || styleIndex >= static_cast<int>(ProsodyStyle::Count)) {
        if (error) *error = "invalid prosody style";
        return false;
    }
    auto in = [](float v, float lo, float hi) {
        return std::isfinite(v) && v >= lo && v <= hi;
    };
    if (!in(speakingRate, 0.5f, 2.0f)) {
        if (error) *error = "speakingRate outside [0.5, 2.0]";
        return false;
    }
    if (!in(pitchRangeScale, 0.25f, 2.0f)) {
        if (error) *error = "pitchRangeScale outside [0.25, 2.0]";
        return false;
    }
    if (!in(intensityScale, 0.0f, 2.0f)) {
        if (error) *error = "intensityScale outside [0.0, 2.0]";
        return false;
    }
    if (!in(pauseScale, 0.0f, 2.0f)) {
        if (error) *error = "pauseScale outside [0.0, 2.0]";
        return false;
    }
    if (!in(emphasis, 0.0f, 1.0f)) {
        if (error) *error = "emphasis outside [0.0, 1.0]";
        return false;
    }
    return expressive.valid(error);
}
