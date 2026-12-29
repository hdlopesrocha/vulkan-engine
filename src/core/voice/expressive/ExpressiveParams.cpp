#include "src/core/voice/expressive/ExpressiveParams.hpp"

#include <algorithm>
#include <cmath>

namespace {
float clampFinite(float value, float lo, float hi, float fallback) {
    if (!std::isfinite(value)) return fallback;
    return std::clamp(value, lo, hi);
}
}  // namespace

void ExpressiveParams::sanitize() {
    pitchBaselineSemitones =
        clampFinite(pitchBaselineSemitones, -3.0f, 3.0f, 0.0f);
    pitchRangeScale = clampFinite(pitchRangeScale, 0.35f, 1.8f, 1.0f);
    pitchDynamicsScale =
        clampFinite(pitchDynamicsScale, 0.25f, 1.6f, 1.0f);
    rateScale = clampFinite(rateScale, 0.6f, 1.6f, 1.0f);
    stressDurationScale =
        clampFinite(stressDurationScale, 0.7f, 1.4f, 1.0f);
    stressAmplitudeScale =
        clampFinite(stressAmplitudeScale, 0.7f, 1.4f, 1.0f);
    stressPitchScale = clampFinite(stressPitchScale, 0.6f, 1.5f, 1.0f);
    amplitudeScale = clampFinite(amplitudeScale, 0.5f, 1.5f, 1.0f);
    pauseScale = clampFinite(pauseScale, 0.5f, 1.8f, 1.0f);
    finalLengtheningScale =
        clampFinite(finalLengtheningScale, 0.6f, 1.5f, 1.0f);
    finalPitchScale = clampFinite(finalPitchScale, 0.4f, 1.8f, 1.0f);
    breathinessAdd = clampFinite(breathinessAdd, -0.15f, 0.55f, 0.0f);
    roughnessAdd = clampFinite(roughnessAdd, -0.10f, 0.30f, 0.0f);
    brightnessAdd = clampFinite(brightnessAdd, -0.30f, 0.30f, 0.0f);
    voicingScale = clampFinite(voicingScale, 0.05f, 1.2f, 1.0f);
    articulationScale =
        clampFinite(articulationScale, 0.80f, 1.25f, 1.0f);
}

bool ExpressiveParams::valid(std::string* error) const {
    auto in = [](float v, float lo, float hi) {
        return std::isfinite(v) && v >= lo && v <= hi;
    };
    if (!in(pitchBaselineSemitones, -3.0f, 3.0f)) {
        if (error) *error = "pitchBaselineSemitones outside [-3, 3]";
        return false;
    }
    if (!in(pitchRangeScale, 0.35f, 1.8f) ||
        !in(pitchDynamicsScale, 0.25f, 1.6f) ||
        !in(rateScale, 0.6f, 1.6f) ||
        !in(stressDurationScale, 0.7f, 1.4f) ||
        !in(stressAmplitudeScale, 0.7f, 1.4f) ||
        !in(stressPitchScale, 0.6f, 1.5f) ||
        !in(amplitudeScale, 0.5f, 1.5f) ||
        !in(pauseScale, 0.5f, 1.8f) ||
        !in(finalLengtheningScale, 0.6f, 1.5f) ||
        !in(finalPitchScale, 0.4f, 1.8f) ||
        !in(breathinessAdd, -0.15f, 0.55f) ||
        !in(roughnessAdd, -0.10f, 0.30f) ||
        !in(brightnessAdd, -0.30f, 0.30f) ||
        !in(voicingScale, 0.05f, 1.2f) ||
        !in(articulationScale, 0.80f, 1.25f)) {
        if (error) *error = "expressive parameter outside valid range";
        return false;
    }
    return true;
}

bool ExpressiveParams::isNeutral() const {
    auto near = [](float a, float b) {
        return std::abs(a - b) <= 1.0e-6f;
    };
    return near(pitchBaselineSemitones, 0.0f) &&
           near(pitchRangeScale, 1.0f) &&
           near(pitchDynamicsScale, 1.0f) && near(rateScale, 1.0f) &&
           near(stressDurationScale, 1.0f) &&
           near(stressAmplitudeScale, 1.0f) &&
           near(stressPitchScale, 1.0f) && near(amplitudeScale, 1.0f) &&
           near(pauseScale, 1.0f) &&
           near(finalLengtheningScale, 1.0f) &&
           near(finalPitchScale, 1.0f) && near(breathinessAdd, 0.0f) &&
           near(roughnessAdd, 0.0f) && near(brightnessAdd, 0.0f) &&
           near(voicingScale, 1.0f) && near(articulationScale, 1.0f);
}

ExpressiveParams ExpressiveParams::neutral() {
    ExpressiveParams p;
    p.sanitize();
    return p;
}

ExpressiveParams ExpressiveParams::interpolate(const ExpressiveParams& a,
                                               const ExpressiveParams& b,
                                               float t) {
    if (!std::isfinite(t)) t = 0.0f;
    t = std::clamp(t, 0.0f, 1.0f);
    auto lerp = [t](float x, float y) { return x + (y - x) * t; };
    ExpressiveParams p;
    p.pitchBaselineSemitones =
        lerp(a.pitchBaselineSemitones, b.pitchBaselineSemitones);
    p.pitchRangeScale = lerp(a.pitchRangeScale, b.pitchRangeScale);
    p.pitchDynamicsScale =
        lerp(a.pitchDynamicsScale, b.pitchDynamicsScale);
    p.rateScale = lerp(a.rateScale, b.rateScale);
    p.stressDurationScale =
        lerp(a.stressDurationScale, b.stressDurationScale);
    p.stressAmplitudeScale =
        lerp(a.stressAmplitudeScale, b.stressAmplitudeScale);
    p.stressPitchScale = lerp(a.stressPitchScale, b.stressPitchScale);
    p.amplitudeScale = lerp(a.amplitudeScale, b.amplitudeScale);
    p.pauseScale = lerp(a.pauseScale, b.pauseScale);
    p.finalLengtheningScale =
        lerp(a.finalLengtheningScale, b.finalLengtheningScale);
    p.finalPitchScale = lerp(a.finalPitchScale, b.finalPitchScale);
    p.breathinessAdd = lerp(a.breathinessAdd, b.breathinessAdd);
    p.roughnessAdd = lerp(a.roughnessAdd, b.roughnessAdd);
    p.brightnessAdd = lerp(a.brightnessAdd, b.brightnessAdd);
    p.voicingScale = lerp(a.voicingScale, b.voicingScale);
    p.articulationScale = lerp(a.articulationScale, b.articulationScale);
    p.sanitize();
    return p;
}
