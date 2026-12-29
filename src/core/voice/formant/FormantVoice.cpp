#include "src/core/voice/formant/FormantVoice.hpp"

#include <algorithm>
#include <cmath>

namespace {
float clampFinite(float value, float lo, float hi, float fallback) {
    if (!std::isfinite(value)) return fallback;
    return std::clamp(value, lo, hi);
}
}  // namespace

void FormantVoice::sanitize() {
    baseF0Hz = clampFinite(baseF0Hz, 70.0f, 320.0f, 120.0f);
    pitchRangeSemitones =
        clampFinite(pitchRangeSemitones, 0.0f, 24.0f, 8.0f);
    pitchVariation = clampFinite(pitchVariation, 0.0f, 1.0f, 0.45f);
    formantScale = clampFinite(formantScale, 0.75f, 1.35f, 1.0f);
    formantBandwidthScale =
        clampFinite(formantBandwidthScale, 0.5f, 2.0f, 1.0f);
    overallGain = clampFinite(overallGain, 0.0f, 1.5f, 0.85f);
    breathiness = clampFinite(breathiness, 0.0f, 1.0f, 0.10f);
    spectralBrightness =
        clampFinite(spectralBrightness, 0.0f, 1.0f, 0.50f);
    roughness = clampFinite(roughness, 0.0f, 1.0f, 0.05f);
    voicingStrength = clampFinite(voicingStrength, 0.0f, 1.0f, 1.0f);
    speakingRate = clampFinite(speakingRate, 0.5f, 2.0f, 1.0f);
}

FormantVoice FormantVoice::neutral() {
    FormantVoice voice;
    voice.sanitize();
    return voice;
}
