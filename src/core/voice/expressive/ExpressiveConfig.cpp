#include "src/core/voice/expressive/ExpressiveConfig.hpp"

#include <algorithm>
#include <cmath>

namespace {
float clampFinite(float value, float lo, float hi, float fallback) {
    if (!std::isfinite(value)) return fallback;
    return std::clamp(value, lo, hi);
}
}  // namespace

void ExpressiveConfig::sanitize() {
    const int emotionIndex = static_cast<int>(emotion);
    if (emotionIndex < 0 ||
        emotionIndex >= static_cast<int>(ExpressiveEmotion::Count))
        emotion = ExpressiveEmotion::Neutral;
    const int styleIndex = static_cast<int>(style);
    if (styleIndex < 0 || styleIndex >= static_cast<int>(DeliveryStyle::Count))
        style = DeliveryStyle::Conversational;
    emotionStrength = clampFinite(emotionStrength, 0.0f, 1.0f, 1.0f);
    styleStrength = clampFinite(styleStrength, 0.0f, 1.0f, 1.0f);
}

bool ExpressiveConfig::valid(std::string* error) const {
    const int emotionIndex = static_cast<int>(emotion);
    if (emotionIndex < 0 ||
        emotionIndex >= static_cast<int>(ExpressiveEmotion::Count)) {
        if (error) *error = "invalid expressive emotion";
        return false;
    }
    const int styleIndex = static_cast<int>(style);
    if (styleIndex < 0 || styleIndex >= static_cast<int>(DeliveryStyle::Count)) {
        if (error) *error = "invalid delivery style";
        return false;
    }
    auto in = [](float v, float lo, float hi) {
        return std::isfinite(v) && v >= lo && v <= hi;
    };
    if (!in(emotionStrength, 0.0f, 1.0f)) {
        if (error) *error = "emotionStrength outside [0, 1]";
        return false;
    }
    if (!in(styleStrength, 0.0f, 1.0f)) {
        if (error) *error = "styleStrength outside [0, 1]";
        return false;
    }
    return true;
}

bool ExpressiveConfig::isNeutral() const {
    return emotion == ExpressiveEmotion::Neutral &&
           style == DeliveryStyle::Conversational && !inferFromPunctuation;
}

bool ExpressiveConfig::hasExplicitSelection() const {
    return emotion != ExpressiveEmotion::Neutral ||
           style != DeliveryStyle::Conversational;
}
