#include "src/core/voice/expressive/ExpressivePresets.hpp"

#include <algorithm>
#include <cmath>

namespace {
float mixScale(float value, float strength) {
    return 1.0f + (value - 1.0f) * strength;
}

float mixAdd(float value, float strength) { return value * strength; }
}  // namespace

ExpressiveParams ExpressivePresets::emotion(ExpressiveEmotion emotion) {
    ExpressiveParams p;
    switch (emotion) {
        case ExpressiveEmotion::Neutral:
            break;
        case ExpressiveEmotion::Happy:
            p.pitchBaselineSemitones = 0.6f;
            p.pitchRangeScale = 1.15f;
            p.pitchDynamicsScale = 1.10f;
            p.rateScale = 1.04f;
            p.stressDurationScale = 1.03f;
            p.stressAmplitudeScale = 1.05f;
            p.stressPitchScale = 1.08f;
            p.amplitudeScale = 1.03f;
            p.pauseScale = 0.92f;
            p.finalLengtheningScale = 1.05f;
            p.finalPitchScale = 1.10f;
            p.breathinessAdd = 0.03f;
            p.brightnessAdd = 0.08f;
            p.articulationScale = 1.04f;
            break;
        case ExpressiveEmotion::Sad:
            p.pitchBaselineSemitones = -1.2f;
            p.pitchRangeScale = 0.72f;
            p.pitchDynamicsScale = 0.75f;
            p.rateScale = 0.84f;
            p.stressDurationScale = 0.92f;
            p.stressAmplitudeScale = 0.88f;
            p.stressPitchScale = 0.82f;
            p.amplitudeScale = 0.88f;
            p.pauseScale = 1.25f;
            p.finalLengtheningScale = 1.15f;
            p.finalPitchScale = 0.85f;
            p.breathinessAdd = 0.12f;
            p.roughnessAdd = 0.02f;
            p.brightnessAdd = -0.12f;
            p.voicingScale = 0.98f;
            p.articulationScale = 0.94f;
            break;
        case ExpressiveEmotion::Angry:
            p.pitchBaselineSemitones = 0.9f;
            p.pitchRangeScale = 1.18f;
            p.pitchDynamicsScale = 1.20f;
            p.rateScale = 1.08f;
            p.stressDurationScale = 1.06f;
            p.stressAmplitudeScale = 1.16f;
            p.stressPitchScale = 1.18f;
            p.amplitudeScale = 1.10f;
            p.pauseScale = 0.82f;
            p.finalLengtheningScale = 0.98f;
            p.finalPitchScale = 1.15f;
            p.breathinessAdd = 0.02f;
            p.roughnessAdd = 0.16f;
            p.brightnessAdd = 0.10f;
            p.voicingScale = 1.05f;
            p.articulationScale = 1.08f;
            break;
        case ExpressiveEmotion::Curious:
            p.pitchBaselineSemitones = 0.5f;
            p.pitchRangeScale = 1.18f;
            p.pitchDynamicsScale = 1.15f;
            p.rateScale = 1.0f;
            p.stressDurationScale = 1.02f;
            p.stressAmplitudeScale = 1.03f;
            p.stressPitchScale = 1.10f;
            p.amplitudeScale = 1.02f;
            p.pauseScale = 1.08f;
            p.finalLengtheningScale = 1.06f;
            p.finalPitchScale = 1.25f;
            p.breathinessAdd = 0.02f;
            p.brightnessAdd = 0.06f;
            p.articulationScale = 1.05f;
            break;
        case ExpressiveEmotion::Surprised:
            p.pitchBaselineSemitones = 1.2f;
            p.pitchRangeScale = 1.32f;
            p.pitchDynamicsScale = 1.25f;
            p.rateScale = 1.06f;
            p.stressDurationScale = 0.98f;
            p.stressAmplitudeScale = 1.12f;
            p.stressPitchScale = 1.25f;
            p.amplitudeScale = 1.08f;
            p.pauseScale = 1.05f;
            p.finalLengtheningScale = 1.02f;
            p.finalPitchScale = 1.30f;
            p.breathinessAdd = 0.08f;
            p.brightnessAdd = 0.10f;
            p.articulationScale = 1.08f;
            break;
        case ExpressiveEmotion::Confident:
            p.pitchBaselineSemitones = -0.3f;
            p.pitchRangeScale = 0.98f;
            p.pitchDynamicsScale = 1.05f;
            p.rateScale = 0.98f;
            p.stressDurationScale = 1.06f;
            p.stressAmplitudeScale = 1.10f;
            p.stressPitchScale = 1.05f;
            p.amplitudeScale = 1.05f;
            p.pauseScale = 0.95f;
            p.finalLengtheningScale = 1.08f;
            p.finalPitchScale = 0.92f;
            p.breathinessAdd = -0.02f;
            p.roughnessAdd = 0.02f;
            p.brightnessAdd = 0.04f;
            p.articulationScale = 1.08f;
            break;
        case ExpressiveEmotion::Worried:
            p.pitchBaselineSemitones = 0.3f;
            p.pitchRangeScale = 0.88f;
            p.pitchDynamicsScale = 1.10f;
            p.rateScale = 0.93f;
            p.stressDurationScale = 0.96f;
            p.stressAmplitudeScale = 0.92f;
            p.stressPitchScale = 0.95f;
            p.amplitudeScale = 0.93f;
            p.pauseScale = 1.20f;
            p.finalLengtheningScale = 1.08f;
            p.finalPitchScale = 1.18f;
            p.breathinessAdd = 0.10f;
            p.roughnessAdd = 0.05f;
            p.brightnessAdd = -0.04f;
            p.articulationScale = 0.97f;
            break;
        case ExpressiveEmotion::Count:
            break;
    }
    p.sanitize();
    return p;
}

ExpressiveParams ExpressivePresets::delivery(DeliveryStyle style) {
    ExpressiveParams p;
    switch (style) {
        case DeliveryStyle::Conversational:
            break;
        case DeliveryStyle::Soft:
            p.pitchBaselineSemitones = -0.4f;
            p.pitchRangeScale = 0.78f;
            p.pitchDynamicsScale = 0.80f;
            p.rateScale = 0.90f;
            p.stressDurationScale = 0.95f;
            p.stressAmplitudeScale = 0.90f;
            p.stressPitchScale = 0.85f;
            p.amplitudeScale = 0.82f;
            p.pauseScale = 1.12f;
            p.finalLengtheningScale = 1.08f;
            p.finalPitchScale = 0.90f;
            p.breathinessAdd = 0.10f;
            p.brightnessAdd = -0.10f;
            p.voicingScale = 0.98f;
            p.articulationScale = 0.98f;
            break;
        case DeliveryStyle::WhisperLike:
            p.pitchBaselineSemitones = -0.2f;
            p.pitchRangeScale = 0.65f;
            p.pitchDynamicsScale = 0.65f;
            p.rateScale = 0.92f;
            p.stressDurationScale = 0.98f;
            p.stressAmplitudeScale = 0.90f;
            p.stressPitchScale = 0.75f;
            p.amplitudeScale = 0.95f;
            p.pauseScale = 1.05f;
            p.finalLengtheningScale = 1.04f;
            p.finalPitchScale = 0.85f;
            p.breathinessAdd = 0.60f;
            p.brightnessAdd = 0.05f;
            p.voicingScale = 0.18f;
            p.articulationScale = 1.0f;
            break;
        case DeliveryStyle::Narration:
            p.pitchBaselineSemitones = -0.3f;
            p.pitchRangeScale = 0.92f;
            p.pitchDynamicsScale = 0.95f;
            p.rateScale = 0.94f;
            p.stressDurationScale = 1.04f;
            p.stressAmplitudeScale = 1.03f;
            p.amplitudeScale = 1.02f;
            p.pauseScale = 1.15f;
            p.finalLengtheningScale = 1.08f;
            p.finalPitchScale = 0.95f;
            p.breathinessAdd = 0.02f;
            p.articulationScale = 1.04f;
            break;
        case DeliveryStyle::Shouting:
            p.pitchBaselineSemitones = 1.0f;
            p.pitchRangeScale = 1.25f;
            p.pitchDynamicsScale = 1.18f;
            p.rateScale = 1.04f;
            p.stressDurationScale = 1.05f;
            p.stressAmplitudeScale = 1.15f;
            p.stressPitchScale = 1.20f;
            p.amplitudeScale = 1.20f;
            p.pauseScale = 0.90f;
            p.finalLengtheningScale = 1.08f;
            p.finalPitchScale = 1.12f;
            p.breathinessAdd = 0.15f;
            p.roughnessAdd = 0.14f;
            p.brightnessAdd = 0.14f;
            p.articulationScale = 1.10f;
            break;
        case DeliveryStyle::RoboticFlat:
            p.pitchBaselineSemitones = 0.0f;
            p.pitchRangeScale = 0.30f;
            p.pitchDynamicsScale = 0.20f;
            p.rateScale = 0.97f;
            p.stressDurationScale = 0.82f;
            p.stressAmplitudeScale = 0.85f;
            p.stressPitchScale = 0.25f;
            p.amplitudeScale = 1.0f;
            p.pauseScale = 1.05f;
            p.finalLengtheningScale = 0.85f;
            p.finalPitchScale = 0.20f;
            p.breathinessAdd = -0.08f;
            p.brightnessAdd = -0.06f;
            p.articulationScale = 0.95f;
            break;
        case DeliveryStyle::Count:
            break;
    }
    p.sanitize();
    return p;
}

ExpressiveParams ExpressivePresets::blendToNeutral(
    const ExpressiveParams& input, float strength) {
    ExpressiveParams p = input;
    p.sanitize();
    if (!std::isfinite(strength)) strength = 0.0f;
    strength = std::clamp(strength, 0.0f, 1.0f);
    p.pitchBaselineSemitones = mixAdd(p.pitchBaselineSemitones, strength);
    p.pitchRangeScale = mixScale(p.pitchRangeScale, strength);
    p.pitchDynamicsScale = mixScale(p.pitchDynamicsScale, strength);
    p.rateScale = mixScale(p.rateScale, strength);
    p.stressDurationScale = mixScale(p.stressDurationScale, strength);
    p.stressAmplitudeScale = mixScale(p.stressAmplitudeScale, strength);
    p.stressPitchScale = mixScale(p.stressPitchScale, strength);
    p.amplitudeScale = mixScale(p.amplitudeScale, strength);
    p.pauseScale = mixScale(p.pauseScale, strength);
    p.finalLengtheningScale = mixScale(p.finalLengtheningScale, strength);
    p.finalPitchScale = mixScale(p.finalPitchScale, strength);
    p.breathinessAdd = mixAdd(p.breathinessAdd, strength);
    p.roughnessAdd = mixAdd(p.roughnessAdd, strength);
    p.brightnessAdd = mixAdd(p.brightnessAdd, strength);
    p.voicingScale = mixScale(p.voicingScale, strength);
    p.articulationScale = mixScale(p.articulationScale, strength);
    p.sanitize();
    return p;
}

ExpressiveParams ExpressivePresets::combine(const ExpressiveParams& a,
                                            const ExpressiveParams& b) {
    ExpressiveParams p;
    p.sanitize();
    p.pitchBaselineSemitones =
        a.pitchBaselineSemitones + b.pitchBaselineSemitones;
    p.pitchRangeScale = a.pitchRangeScale * b.pitchRangeScale;
    p.pitchDynamicsScale = a.pitchDynamicsScale * b.pitchDynamicsScale;
    p.rateScale = a.rateScale * b.rateScale;
    p.stressDurationScale = a.stressDurationScale * b.stressDurationScale;
    p.stressAmplitudeScale = a.stressAmplitudeScale * b.stressAmplitudeScale;
    p.stressPitchScale = a.stressPitchScale * b.stressPitchScale;
    p.amplitudeScale = a.amplitudeScale * b.amplitudeScale;
    p.pauseScale = a.pauseScale * b.pauseScale;
    p.finalLengtheningScale =
        a.finalLengtheningScale * b.finalLengtheningScale;
    p.finalPitchScale = a.finalPitchScale * b.finalPitchScale;
    p.breathinessAdd = a.breathinessAdd + b.breathinessAdd;
    p.roughnessAdd = a.roughnessAdd + b.roughnessAdd;
    p.brightnessAdd = a.brightnessAdd + b.brightnessAdd;
    p.voicingScale = a.voicingScale * b.voicingScale;
    p.articulationScale = a.articulationScale * b.articulationScale;
    p.sanitize();
    return p;
}
