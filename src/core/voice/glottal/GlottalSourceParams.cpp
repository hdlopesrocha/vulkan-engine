#include "src/core/voice/glottal/GlottalSourceParams.hpp"

#include <algorithm>
#include <cmath>

namespace {
float clampFinite(float value, float lo, float hi, float fallback) {
    if (!std::isfinite(value)) return fallback;
    return std::clamp(value, lo, hi);
}
}  // namespace

void GlottalSourceParams::sanitize() {
    openQuotient = clampFinite(openQuotient, 0.35f, 0.85f, 0.62f);
    closingPhaseRatio =
        clampFinite(closingPhaseRatio, 0.20f, 0.75f, 0.45f);
    spectralTilt = clampFinite(spectralTilt, 0.0f, 1.0f, 0.50f);
    voicingStrength = clampFinite(voicingStrength, 0.0f, 1.0f, 1.0f);
    breathiness = clampFinite(breathiness, 0.0f, 1.0f, 0.10f);
    jitter = clampFinite(jitter, 0.0f, 1.0f, 0.05f);
    roughness = clampFinite(roughness, 0.0f, 1.0f, 0.05f);
}

bool GlottalSourceParams::valid() const {
    auto in = [](float v, float lo, float hi) {
        return std::isfinite(v) && v >= lo && v <= hi;
    };
    return in(openQuotient, 0.35f, 0.85f) &&
           in(closingPhaseRatio, 0.20f, 0.75f) &&
           in(spectralTilt, 0.0f, 1.0f) &&
           in(voicingStrength, 0.0f, 1.0f) &&
           in(breathiness, 0.0f, 1.0f) &&
           in(jitter, 0.0f, 1.0f) &&
           in(roughness, 0.0f, 1.0f);
}

GlottalSourceParams GlottalSourceParams::neutral() {
    GlottalSourceParams p;
    p.sanitize();
    return p;
}

GlottalSourceParams GlottalSourceParams::fromVoice(const FormantVoice& voice) {
    GlottalSourceParams p;
    const float brightness =
        clampFinite(voice.spectralBrightness, 0.0f, 1.0f, 0.50f);
    p.spectralTilt = std::clamp(1.0f - brightness, 0.0f, 1.0f);
    p.openQuotient =
        std::clamp(0.70f - 0.16f * brightness, 0.35f, 0.85f);
    p.closingPhaseRatio =
        std::clamp(0.52f - 0.14f * brightness, 0.20f, 0.75f);
    p.voicingStrength =
        clampFinite(voice.voicingStrength, 0.0f, 1.0f, 1.0f);
    p.breathiness = clampFinite(voice.breathiness, 0.0f, 1.0f, 0.10f);
    p.jitter = clampFinite(voice.roughness, 0.0f, 1.0f, 0.05f);
    p.roughness = clampFinite(voice.roughness, 0.0f, 1.0f, 0.05f);
    return p;
}
