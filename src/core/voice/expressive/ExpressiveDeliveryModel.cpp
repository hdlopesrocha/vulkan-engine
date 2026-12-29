#include "src/core/voice/expressive/ExpressiveDeliveryModel.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <sstream>

#include "src/core/voice/expressive/ExpressivePresets.hpp"
#include "src/core/voice/phoneme/EnglishPhoneme.hpp"
#include "src/core/voice/phoneme/EnglishPhonemeTraits.hpp"

namespace {
float clampF(float value, float lo, float hi, float fallback) {
    if (!std::isfinite(value)) return fallback;
    return std::clamp(value, lo, hi);
}

ExpressiveParams cueEmotionParams() {
    ExpressiveParams curious = ExpressivePresets::emotion(
        ExpressiveEmotion::Curious);
    return ExpressivePresets::blendToNeutral(curious, 0.5f);
}

void applyExclamationEmphasis(ExpressiveParams& p) {
    p.stressDurationScale = clampF(p.stressDurationScale * 1.06f, 0.7f, 1.4f,
                                   1.0f);
    p.stressAmplitudeScale = clampF(p.stressAmplitudeScale * 1.10f, 0.7f,
                                    1.4f, 1.0f);
    p.stressPitchScale = clampF(p.stressPitchScale * 1.12f, 0.6f, 1.5f, 1.0f);
    p.pitchDynamicsScale = clampF(p.pitchDynamicsScale * 1.08f, 0.25f, 1.6f,
                                  1.0f);
    p.finalLengtheningScale = clampF(p.finalLengtheningScale * 1.05f, 0.6f,
                                     1.5f, 1.0f);
    p.amplitudeScale = clampF(p.amplitudeScale * 1.03f, 0.5f, 1.5f, 1.0f);
}
}  // namespace

ExpressiveParams ExpressiveDeliveryModel::resolve(
    const ExpressiveConfig& inputConfig, const ExpressiveCues* cues,
    ExpressiveDiagnostics* diagnostics) {
    ExpressiveConfig config = inputConfig;
    if (!config.valid()) config.sanitize();
    config.sanitize();
    const bool explicitSelection = config.hasExplicitSelection();
    ExpressiveParams emotion = ExpressivePresets::blendToNeutral(
        ExpressivePresets::emotion(config.emotion), config.emotionStrength);
    ExpressiveParams style = ExpressivePresets::blendToNeutral(
        ExpressivePresets::delivery(config.style), config.styleStrength);
    ExpressiveParams out = ExpressivePresets::combine(emotion, style);
    bool cuesApplied = false;
    if (config.inferFromPunctuation && cues != nullptr) {
        if (!explicitSelection) {
            if (cues->question) {
                out = ExpressivePresets::combine(out, cueEmotionParams());
                cuesApplied = true;
            }
            if (cues->exclamation) {
                applyExclamationEmphasis(out);
                cuesApplied = true;
            }
        }
        if (cues->ellipsis) cuesApplied = true;
    }
    out.sanitize();
    if (diagnostics) {
        *diagnostics = ExpressiveDiagnostics{};
        diagnostics->resolved = out;
        if (cues) diagnostics->cues = *cues;
        diagnostics->explicitSelection = explicitSelection;
        diagnostics->cuesApplied = cuesApplied;
        diagnostics->maxPitchOffsetSemitones =
            out.pitchBaselineSemitones;
    }
    return out;
}

FormantVoice ExpressiveDeliveryModel::voiceQuality(
    const FormantVoice& identityVoice, const ExpressiveParams& inputParams) {
    FormantVoice out = identityVoice;
    out.sanitize();
    ExpressiveParams params = inputParams;
    params.sanitize();
    out.breathiness =
        clampF(out.breathiness + params.breathinessAdd, 0.0f, 1.0f, 0.10f);
    out.roughness =
        clampF(out.roughness + params.roughnessAdd, 0.0f, 1.0f, 0.05f);
    out.spectralBrightness =
        clampF(out.spectralBrightness + params.brightnessAdd, 0.0f, 1.0f,
               0.50f);
    out.voicingStrength = clampF(out.voicingStrength * params.voicingScale,
                                 0.0f, 1.0f, 1.0f);
    return out;
}

void ExpressiveDeliveryModel::applyToPlan(FormantSynthesisPlan& plan,
                                           const ExpressiveParams& inputParams,
                                           ExpressiveDiagnostics* diagnostics) {
    ExpressiveParams params = inputParams;
    params.sanitize();
    ExpressiveDiagnostics local;
    local.resolved = params;
    local.identityParametersUnchanged = true;
    if (!plan.valid()) {
        if (diagnostics) *diagnostics = local;
        return;
    }
    if (params.isNeutral()) {
        plan.expression = ExpressiveParams::neutral();
        if (diagnostics) *diagnostics = local;
        return;
    }
    plan.expression = params;
    const bool qualityActive =
        std::abs(params.breathinessAdd) > 1.0e-5f ||
        std::abs(params.roughnessAdd) > 1.0e-5f ||
        std::abs(params.brightnessAdd) > 1.0e-5f ||
        std::abs(params.voicingScale - 1.0f) > 1.0e-5f;
    const bool articulationActive =
        std::abs(params.articulationScale - 1.0f) > 1.0e-5f;
    local.minExpressiveWeight = 1.0f;
    local.maxExpressiveWeight = 1.0f;
    for (FormantSegment& seg : plan.segments) {
        if (seg.isSilence) {
            seg.expressiveWeight = 1.0f;
            continue;
        }
        ++local.segmentsVisited;
        if (qualityActive) {
            const double stress = std::clamp(static_cast<double>(seg.stress),
                                             0.0, 1.0);
            const double weightBase = 0.88 + 0.22 * stress +
                                      (seg.sentenceEnd ? 0.04 : 0.0);
            seg.expressiveWeight = static_cast<float>(
                std::clamp(weightBase, 0.75, 1.25));
            local.minExpressiveWeight =
                std::min(local.minExpressiveWeight, seg.expressiveWeight);
            local.maxExpressiveWeight =
                std::max(local.maxExpressiveWeight, seg.expressiveWeight);
            ++local.segmentsModulated;
        } else {
            seg.expressiveWeight = 1.0f;
        }
        const EnglishPhoneme ph = static_cast<EnglishPhoneme>(seg.symbolId);
        if (!englishPhonemeIsValid(ph)) continue;
        if (!englishPhonemeIsVowel(ph)) continue;
        if (!articulationActive) continue;
        const double stress = std::clamp(static_cast<double>(seg.stress),
                                         0.0, 1.0);
        const double localScale = 1.0 + (params.articulationScale - 1.0) *
                                            (0.85 + 0.30 * stress);
        auto scaleAround = [&](float& v, float anchor, float minV,
                               float maxV) {
            const float before = v;
            const float target = static_cast<float>(
                anchor + (static_cast<double>(v) - anchor) * localScale);
            const float lo = std::max(minV, before * 0.85f);
            const float hi = std::min(maxV, before * 1.15f);
            v = clampF(target, lo, std::max(lo, hi), before);
            local.maxFormantShiftHz =
                std::max(local.maxFormantShiftHz, std::abs(v - before));
        };
        FormantPhonemeParams& p = seg.target;
        scaleAround(p.f1, 500.0f, 180.0f, 1150.0f);
        scaleAround(p.f2, 1500.0f, 450.0f, 3200.0f);
        scaleAround(p.f3, 2500.0f, 1100.0f, 4600.0f);
        if (p.f1End > 0.0f && p.f2End > 0.0f && p.f3End > 0.0f) {
            scaleAround(p.f1End, 500.0f, 180.0f, 1150.0f);
            scaleAround(p.f2End, 1500.0f, 450.0f, 3200.0f);
            scaleAround(p.f3End, 2500.0f, 1100.0f, 4600.0f);
        }
        p.f2 = std::max(p.f2, p.f1 + 80.0f);
        p.f3 = std::max(p.f3, p.f2 + 120.0f);
        p.f4 = std::max(p.f4, p.f3 + 150.0f);
        if (p.f1End > 0.0f && p.f2End > 0.0f && p.f3End > 0.0f) {
            p.f2End = std::max(p.f2End, p.f1End + 80.0f);
            p.f3End = std::max(p.f3End, p.f2End + 100.0f);
        }
        ++local.vowelsModulated;
        ++local.articulationAdjustedSegments;
        ++local.segmentsModulated;
    }
    if (diagnostics) *diagnostics = local;
}

std::string ExpressiveDeliveryModel::describe(const ExpressiveConfig& input) {
    ExpressiveConfig config = input;
    if (!config.valid()) config.sanitize();
    std::ostringstream os;
    os << "emotion=" << expressiveEmotionKey(config.emotion)
       << " emotionStrength=" << config.emotionStrength
       << " style=" << deliveryStyleKey(config.style)
       << " styleStrength=" << config.styleStrength
       << " inferPunctuation=" << (config.inferFromPunctuation ? 1 : 0);
    return os.str();
}
