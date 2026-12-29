#include "src/core/voice/formant/FormantSynthesizer.hpp"

#include "src/core/voice/glottal/GlottalSourceModel.hpp"
#include "src/core/voice/glottal/GlottalSourceParams.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr float kTwoPiF = 6.28318530717958647692f;

double clampDouble(double value, double lo, double hi) {
    if (!std::isfinite(value)) return lo;
    return std::min(std::max(value, lo), hi);
}

uint32_t xorshift(uint32_t& state) {
    if (state == 0u) state = 0x9E3779B9u;
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

float unitNoise(uint32_t& state) {
    return static_cast<float>(xorshift(state) & 0xFFFFFFu) / 8388608.0f - 1.0f;
}

// Two-pole resonator with unity peak normalization A = 1 - r. Stable for
// 0 < bw < sampleRate and 0 < f < sampleRate/2; frequencies/bandwidths are
// clamped again at coefficient update. Double state keeps coefficients and
// small-signal recursion well conditioned.
struct Resonator {
    double b1 = 0.0;
    double b2 = 0.0;
    double a0 = 1.0;
    double y1 = 0.0;
    double y2 = 0.0;

    void set(double freq, double bandwidth, double sampleRate) {
        const double fs = std::max(1.0, sampleRate);
        const double f = clampDouble(freq, 40.0, fs * 0.45);
        const double bw = clampDouble(bandwidth, 20.0, fs * 0.25);
        const double r = std::exp(-kPi * bw / fs);
        const double theta = 2.0 * kPi * f / fs;
        b1 = 2.0 * r * std::cos(theta);
        b2 = -r * r;
        a0 = 1.0 - b1 - b2;
    }

    double process(double x) {
        const double y = a0 * x + b1 * y1 + b2 * y2;
        y2 = y1;
        y1 = y;
        if (!std::isfinite(y) || std::abs(y) > 1.0e6) {
            y1 = 0.0;
            y2 = 0.0;
            return 0.0;
        }
        return y;
    }

    void reset() { y1 = 0.0; y2 = 0.0; }
};

double smoothstep(double t) {
    t = clampDouble(t, 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

void approach(float& value, float target, float alpha) {
    value += (target - value) * alpha;
    if (!std::isfinite(value)) value = target;
}

void approachParams(ExpressiveParams& value, const ExpressiveParams& target,
                    float alpha) {
    approach(value.pitchBaselineSemitones, target.pitchBaselineSemitones, alpha);
    approach(value.pitchRangeScale, target.pitchRangeScale, alpha);
    approach(value.pitchDynamicsScale, target.pitchDynamicsScale, alpha);
    approach(value.rateScale, target.rateScale, alpha);
    approach(value.stressDurationScale, target.stressDurationScale, alpha);
    approach(value.stressAmplitudeScale, target.stressAmplitudeScale, alpha);
    approach(value.stressPitchScale, target.stressPitchScale, alpha);
    approach(value.amplitudeScale, target.amplitudeScale, alpha);
    approach(value.pauseScale, target.pauseScale, alpha);
    approach(value.finalLengtheningScale, target.finalLengtheningScale, alpha);
    approach(value.finalPitchScale, target.finalPitchScale, alpha);
    approach(value.breathinessAdd, target.breathinessAdd, alpha);
    approach(value.roughnessAdd, target.roughnessAdd, alpha);
    approach(value.brightnessAdd, target.brightnessAdd, alpha);
    approach(value.voicingScale, target.voicingScale, alpha);
    approach(value.articulationScale, target.articulationScale, alpha);
}

bool paramsClose(const ExpressiveParams& a, const ExpressiveParams& b) {
    auto near = [](float x, float y) { return std::abs(x - y) < 1.0e-5f; };
    return near(a.pitchBaselineSemitones, b.pitchBaselineSemitones) &&
           near(a.pitchRangeScale, b.pitchRangeScale) &&
           near(a.pitchDynamicsScale, b.pitchDynamicsScale) &&
           near(a.rateScale, b.rateScale) &&
           near(a.stressDurationScale, b.stressDurationScale) &&
           near(a.stressAmplitudeScale, b.stressAmplitudeScale) &&
           near(a.stressPitchScale, b.stressPitchScale) &&
           near(a.amplitudeScale, b.amplitudeScale) &&
           near(a.pauseScale, b.pauseScale) &&
           near(a.finalLengtheningScale, b.finalLengtheningScale) &&
           near(a.finalPitchScale, b.finalPitchScale) &&
           near(a.breathinessAdd, b.breathinessAdd) &&
           near(a.roughnessAdd, b.roughnessAdd) &&
           near(a.brightnessAdd, b.brightnessAdd) &&
           near(a.voicingScale, b.voicingScale) &&
           near(a.articulationScale, b.articulationScale);
}

}  // namespace

struct FormantSynthesizer::State {
    // Smoothed formant / noise filter controls.
    double f1 = 500.0, f2 = 1500.0, f3 = 2500.0, f4 = 3500.0;
    double bw1 = 80.0, bw2 = 100.0, bw3 = 140.0, bw4 = 200.0;
    double noiseCenter = 2500.0;
    double noiseBandwidth = 1200.0;
    double voiced = 0.0;
    double noise = 0.0;
    double amplitude = 0.0;
    double nasal = 0.0;

    // Persistent DSP state.
    GlottalSourceModel glottal;
    double previousCascade = 0.0;
    double dcX1 = 0.0;
    double dcY1 = 0.0;

    Resonator r1, r2, r3, r4;
    Resonator nasalRes;
    Resonator noiseRes;
    Resonator noiseResHigh;
    uint32_t noiseRng = 0x1234567u;

    double alphaFormant = 0.0;
    double alphaAmplitude = 0.0;
    uint64_t alphaSegmentIndex = 0xFFFFFFFFFFFFFFFFull;
    uint64_t lastCoefficientUpdate = 0xFFFFFFFFFFFFFFFFull;
};

namespace {

void applyTargetFormants(const FormantVoice& voice, const FormantSegment& seg,
                         double u, int sampleRate, double& f1, double& f2,
                         double& f3, double& f4, double& bw1, double& bw2,
                         double& bw3, double& bw4, double& noiseCenter,
                         double& noiseBandwidth) {
    const FormantPhonemeParams& p = seg.target;
    const double glide = p.f1End > 0.0f && p.f2End > 0.0f && p.f3End > 0.0f
        ? smoothstep(u) : 0.0;
    auto lerp = [&](double a, double b) { return a + (b - a) * glide; };
    const double upper = static_cast<double>(sampleRate) * 0.45;
    const double scale = static_cast<double>(voice.formantScale);
    const double bwScale = static_cast<double>(voice.formantBandwidthScale);
    f1 = clampDouble(lerp(p.f1, p.f1End) * scale, 180.0, std::min(1200.0, upper));
    f2 = clampDouble(lerp(p.f2, p.f2End) * scale, 450.0, std::min(3400.0, upper));
    f3 = clampDouble(lerp(p.f3, p.f3End) * scale, 1100.0, std::min(4800.0, upper));
    f4 = clampDouble(static_cast<double>(p.f4) * scale, 1800.0,
                     std::min(6200.0, upper));
    bw1 = clampDouble(static_cast<double>(p.bw1) * bwScale, 35.0, 900.0);
    bw2 = clampDouble(static_cast<double>(p.bw2) * bwScale, 40.0, 1100.0);
    bw3 = clampDouble(static_cast<double>(p.bw3) * bwScale, 50.0, 1400.0);
    bw4 = clampDouble(static_cast<double>(p.bw4) * bwScale, 60.0, 1800.0);
    noiseCenter = clampDouble(static_cast<double>(p.noiseCenter), 80.0,
                              std::min(9500.0, upper));
    noiseBandwidth = clampDouble(static_cast<double>(p.noiseBandwidth), 80.0,
                                 7000.0);
}


}  // namespace

FormantSynthesizer::FormantSynthesizer() : state_(std::make_unique<State>()) {}
FormantSynthesizer::~FormantSynthesizer() = default;

bool FormantSynthesizer::prepare(const FormantSynthesisPlan& plan,
                                 const FormantVoice& inputVoice,
                                 const FormantSynthConfig& inputConfig,
                                 std::string* error) {
    prepared_ = false;
    finished_ = false;
    FormantSynthConfig config = inputConfig;
    if (!config.valid(error)) return false;
    FormantVoice voice = inputVoice;
    voice.sanitize();
    if (!plan.valid()) {
        if (error) *error = "invalid synthesis plan";
        return false;
    }
    if (plan.sampleRate != config.sampleRate) {
        if (error) *error = "plan/config sampleRate mismatch";
        return false;
    }
    config_ = config;
    voice_ = voice;
    targetVoice_ = voice;
    voiceSmoothAlpha_ = 1.0;
    plan_ = plan;  // allocation outside render path
    expression_ = plan_.expression;
    expression_.sanitize();
    targetExpression_ = expression_;
    expressionSmoothAlpha_ = 1.0;
    State& s = *state_;
    s.voiced = 0.0; s.noise = 0.0; s.amplitude = 0.0; s.nasal = 0.0;
    s.previousCascade = 0.0; s.dcX1 = 0.0; s.dcY1 = 0.0;
    s.r1.reset(); s.r2.reset(); s.r3.reset(); s.r4.reset();
    s.nasalRes.reset(); s.noiseRes.reset(); s.noiseResHigh.reset();
    s.nasalRes.set(260.0, 150.0, static_cast<double>(config_.sampleRate));
    s.lastCoefficientUpdate = 0xFFFFFFFFFFFFFFFFull;
    s.alphaSegmentIndex = 0xFFFFFFFFFFFFFFFFull;
    cancelled_.store(false, std::memory_order_release);
    frameIndex_ = 0;
    segmentIndex_ = 0;
    lastBlockFrames_ = 0;
    state_->alphaFormant =
        1.0 - std::exp(-1.0 / (config_.transitionSeconds * config_.sampleRate));
    const double ampTau = 0.008;
    state_->alphaAmplitude =
        1.0 - std::exp(-1.0 / (ampTau * config_.sampleRate));
    state_->noiseRng = plan_.seed ^ 0xA511E9B3u;
    if (state_->noiseRng == 0u) state_->noiseRng = 1u;
    state_->glottal.reset(plan_.seed ^ 0x63D83595u);
    // Seed smoothed targets from the first non-silence segment so the very
    // first voiced sample is already near its formant region.
    for (const FormantSegment& seg : plan_.segments) {
        if (seg.isSilence) continue;
        double f1, f2, f3, f4, bw1, bw2, bw3, bw4, nc, nb;
        applyTargetFormants(voice_, seg, 0.0, config_.sampleRate, f1, f2, f3,
                            f4, bw1, bw2, bw3, bw4, nc, nb);
        state_->f1 = f1; state_->f2 = f2; state_->f3 = f3; state_->f4 = f4;
        state_->bw1 = bw1; state_->bw2 = bw2;
        state_->bw3 = bw3; state_->bw4 = bw4;
        state_->noiseCenter = nc; state_->noiseBandwidth = nb;
        break;
    }
    prepared_ = true;
    return true;
}

void FormantSynthesizer::reset() {
    if (!prepared_) return;
    FormantSynthConfig config = config_;
    FormantVoice voice = targetVoice_;
    FormantSynthesisPlan plan = plan_;
    prepare(plan, voice, config, nullptr);
}

void FormantSynthesizer::setVoiceTarget(const FormantVoice& inputVoice,
                                        float transitionSeconds) {
    FormantVoice target = inputVoice;
    target.sanitize();
    targetVoice_ = target;
    if (!prepared_) {
        voice_ = target;
        voiceSmoothAlpha_ = 1.0;
        return;
    }
    if (!std::isfinite(transitionSeconds) || transitionSeconds <= 0.0f) {
        voice_ = target;
        voiceSmoothAlpha_ = 1.0;
        return;
    }
    const double seconds = std::min(static_cast<double>(transitionSeconds), 2.0);
    voiceSmoothAlpha_ =
        1.0 - std::exp(-1.0 / (seconds * static_cast<double>(config_.sampleRate)));
}

void FormantSynthesizer::setExpressiveTarget(
    const ExpressiveParams& inputParams, float transitionSeconds) {
    ExpressiveParams target = inputParams;
    target.sanitize();
    targetExpression_ = target;
    if (!prepared_) {
        expression_ = target;
        expressionSmoothAlpha_ = 1.0;
        return;
    }
    if (!std::isfinite(transitionSeconds) || transitionSeconds <= 0.0f) {
        expression_ = target;
        expressionSmoothAlpha_ = 1.0;
        return;
    }
    const double seconds =
        std::min(static_cast<double>(transitionSeconds), 2.0);
    expressionSmoothAlpha_ =
        1.0 - std::exp(-1.0 / (seconds * static_cast<double>(config_.sampleRate)));
}

void FormantSynthesizer::cancel() {
    cancelled_.store(true, std::memory_order_release);
    finished_ = true;
}

bool FormantSynthesizer::cancelled() const {
    return cancelled_.load(std::memory_order_acquire);
}

bool FormantSynthesizer::isFinished() const {
    return !prepared_ || finished_ ||
           frameIndex_ >= static_cast<uint64_t>(plan_.totalFrames);
}

bool FormantSynthesizer::prepared() const { return prepared_; }

std::size_t FormantSynthesizer::renderBlock(float* out, std::size_t frames) {
    if (!out || frames == 0u) {
        lastBlockFrames_ = 0u;
        return 0u;
    }
    if (!prepared_ || finished_ ||
        cancelled_.load(std::memory_order_acquire)) {
        std::fill(out, out + frames, 0.0f);
        lastBlockFrames_ = 0u;
        finished_ = true;
        return 0u;
    }
    const double sampleRate = static_cast<double>(config_.sampleRate);
    const double burstDecay =
        std::max(0.001, static_cast<double>(config_.burstDecaySeconds));
    const double outputLimit =
        clampDouble(static_cast<double>(config_.outputLimit), 0.5, 1.0);
    const double fadeFrames = std::min(0.005 * sampleRate,
                                       double(plan_.totalFrames) * 0.25);
    std::size_t rendered = 0u;
    State& s = *state_;
    for (std::size_t n = 0; n < frames; ++n) {
        if (frameIndex_ >= static_cast<uint64_t>(plan_.totalFrames)) {
            finished_ = true;
            break;
        }
        if ((n & 63u) == 0u &&
            cancelled_.load(std::memory_order_acquire)) {
            finished_ = true;
            break;
        }
        while (segmentIndex_ + 1u < plan_.segments.size() &&
               frameIndex_ >= plan_.segments[segmentIndex_].startFrame +
                                   plan_.segments[segmentIndex_].frameCount) {
            ++segmentIndex_;
        }
        if (voiceSmoothAlpha_ < 1.0) {
            const float a = static_cast<float>(voiceSmoothAlpha_);
            voice_.baseF0Hz += (targetVoice_.baseF0Hz - voice_.baseF0Hz) * a;
            voice_.pitchRangeSemitones +=
                (targetVoice_.pitchRangeSemitones - voice_.pitchRangeSemitones) * a;
            voice_.pitchVariation +=
                (targetVoice_.pitchVariation - voice_.pitchVariation) * a;
            voice_.formantScale +=
                (targetVoice_.formantScale - voice_.formantScale) * a;
            voice_.formantBandwidthScale +=
                (targetVoice_.formantBandwidthScale - voice_.formantBandwidthScale) * a;
            voice_.overallGain +=
                (targetVoice_.overallGain - voice_.overallGain) * a;
            voice_.breathiness +=
                (targetVoice_.breathiness - voice_.breathiness) * a;
            voice_.spectralBrightness +=
                (targetVoice_.spectralBrightness - voice_.spectralBrightness) * a;
            voice_.roughness += (targetVoice_.roughness - voice_.roughness) * a;
            voice_.voicingStrength +=
                (targetVoice_.voicingStrength - voice_.voicingStrength) * a;
            voice_.speakingRate +=
                (targetVoice_.speakingRate - voice_.speakingRate) * a;
        }
        if (expressionSmoothAlpha_ < 1.0) {
            const float a = static_cast<float>(expressionSmoothAlpha_);
            approachParams(expression_, targetExpression_, a);
            if (paramsClose(expression_, targetExpression_)) {
                expression_ = targetExpression_;
                expressionSmoothAlpha_ = 1.0;
            }
        }
        const FormantSegment& seg = plan_.segments[segmentIndex_];
        const bool expressionActive =
            !expression_.isNeutral() || !plan_.expression.isNeutral() ||
            !targetExpression_.isNeutral() || expressionSmoothAlpha_ < 1.0;
        FormantVoice effectiveVoice = voice_;
        double exprPitchDeltaSemitones = 0.0;
        double exprAmpScale = 1.0;
        if (expressionActive) {
            const double weight =
                clampDouble(static_cast<double>(seg.expressiveWeight), 0.5, 1.25);
            effectiveVoice.breathiness = static_cast<float>(clampDouble(
                static_cast<double>(voice_.breathiness) +
                    expression_.breathinessAdd * weight,
                0.0, 1.0));
            effectiveVoice.roughness = static_cast<float>(clampDouble(
                static_cast<double>(voice_.roughness) +
                    expression_.roughnessAdd * weight,
                0.0, 1.0));
            effectiveVoice.spectralBrightness = static_cast<float>(clampDouble(
                static_cast<double>(voice_.spectralBrightness) +
                    expression_.brightnessAdd * weight,
                0.0, 1.0));
            const double voicingFactor =
                1.0 + (static_cast<double>(expression_.voicingScale) - 1.0) *
                          weight;
            effectiveVoice.voicingStrength = static_cast<float>(clampDouble(
                static_cast<double>(voice_.voicingStrength) * voicingFactor,
                0.0, 1.0));
            exprPitchDeltaSemitones =
                static_cast<double>(expression_.pitchBaselineSemitones) -
                static_cast<double>(plan_.expression.pitchBaselineSemitones);
            const double baseAmp =
                static_cast<double>(plan_.expression.amplitudeScale) > 1.0e-4
                    ? static_cast<double>(plan_.expression.amplitudeScale)
                    : 1.0;
            exprAmpScale =
                clampDouble(static_cast<double>(expression_.amplitudeScale) /
                                baseAmp,
                            0.25, 4.0);
        }
        const FormantVoice& sourceVoice =
            expressionActive ? effectiveVoice : voice_;
        if (segmentIndex_ != s.alphaSegmentIndex) {
            const double fScale =
                clampDouble(static_cast<double>(seg.formantTransitionScale),
                            0.25, 2.0);
            const double fTau = clampDouble(
                static_cast<double>(config_.transitionSeconds) * fScale,
                0.003, 0.12);
            s.alphaFormant = 1.0 - std::exp(-1.0 / (fTau * sampleRate));
            const double nScale =
                clampDouble(static_cast<double>(seg.noiseTransitionScale),
                            0.2, 2.0);
            const double aTau =
                clampDouble(0.008 * nScale, 0.002, 0.04);
            s.alphaAmplitude = 1.0 - std::exp(-1.0 / (aTau * sampleRate));
            s.alphaSegmentIndex = segmentIndex_;
        }
        const double basePitch = clampDouble(
            static_cast<double>(voice_.baseF0Hz), 70.0, 320.0);
        const double masterGain = clampDouble(
            static_cast<double>(voice_.overallGain), 0.0, 1.5);
        const uint64_t localFrame = frameIndex_ - seg.startFrame;
        const double u = seg.frameCount > 1u
            ? static_cast<double>(localFrame) /
                  static_cast<double>(seg.frameCount - 1u)
            : 0.0;

        double tf1, tf2, tf3, tf4, tbw1, tbw2, tbw3, tbw4, tnc, tnb;
        applyTargetFormants(voice_, seg, u, config_.sampleRate, tf1, tf2, tf3,
                            tf4, tbw1, tbw2, tbw3, tbw4, tnc, tnb);

        double targetVoiced = 0.0;
        double targetNoise = 0.0;
        double targetAmplitude = 0.0;
        double targetNasal = 0.0;
        const FormantPhonemeParams& p = seg.target;
        if (!seg.isSilence) {
            targetNasal = static_cast<double>(p.nasal);
            if (p.closure > 0.0f) {
                const double closureFrames =
                    static_cast<double>(p.closure) *
                    static_cast<double>(seg.frameCount);
                if (static_cast<double>(localFrame) < closureFrames) {
                    targetVoiced = static_cast<double>(p.voiced) *
                                   static_cast<double>(config_.stopClosureLevel);
                    targetNoise = 0.0;
                    targetAmplitude = static_cast<double>(seg.amplitude);
                } else {
                    const double releaseSeconds =
                        (static_cast<double>(localFrame) - closureFrames) /
                        sampleRate;
                    const double burstEnv =
                        std::exp(-releaseSeconds / burstDecay);
                    targetNoise = static_cast<double>(p.noise) +
                                  static_cast<double>(p.burst) * burstEnv;
                    targetVoiced = static_cast<double>(p.voiced);
                    targetAmplitude = static_cast<double>(seg.amplitude);
                }
            } else {
                targetVoiced = static_cast<double>(p.voiced);
                targetNoise = static_cast<double>(p.noise);
                targetAmplitude = static_cast<double>(seg.amplitude);
            }
            targetVoiced *= clampDouble(
                static_cast<double>(sourceVoice.voicingStrength), 0.0, 1.0);
            // Nasal approximation: reduced upper-tract energy/amplitude; no
            // antiformant in this phase (documented limitation).
            if (targetNasal > 0.0) {
                targetVoiced *= 1.0 - 0.12 * targetNasal;
                targetAmplitude *= 1.0 - 0.05 * targetNasal;
            }
        }

        s.f1 += (tf1 - s.f1) * s.alphaFormant;
        s.f2 += (tf2 - s.f2) * s.alphaFormant;
        s.f3 += (tf3 - s.f3) * s.alphaFormant;
        s.f4 += (tf4 - s.f4) * s.alphaFormant;
        s.bw1 += (tbw1 - s.bw1) * s.alphaFormant;
        s.bw2 += (tbw2 - s.bw2) * s.alphaFormant;
        s.bw3 += (tbw3 - s.bw3) * s.alphaFormant;
        s.bw4 += (tbw4 - s.bw4) * s.alphaFormant;
        s.noiseCenter += (tnc - s.noiseCenter) * s.alphaFormant;
        s.noiseBandwidth += (tnb - s.noiseBandwidth) * s.alphaFormant;
        s.voiced += (targetVoiced - s.voiced) * s.alphaAmplitude;
        s.noise += (targetNoise - s.noise) * s.alphaAmplitude;
        s.amplitude += (targetAmplitude - s.amplitude) * s.alphaAmplitude;
        s.nasal += (targetNasal - s.nasal) * s.alphaFormant;

        if ((frameIndex_ & 15u) == 0u ||
            s.lastCoefficientUpdate == 0xFFFFFFFFFFFFFFFFull) {
            s.r1.set(s.f1, s.bw1, sampleRate);
            s.r2.set(s.f2, s.bw2, sampleRate);
            s.r3.set(s.f3, s.bw3, sampleRate);
            s.r4.set(s.f4, s.bw4, sampleRate);
            s.noiseRes.set(s.noiseCenter, s.noiseBandwidth, sampleRate);
            s.noiseResHigh.set(
                clampDouble(s.noiseCenter * 1.55, 200.0, sampleRate * 0.42),
                clampDouble(s.noiseBandwidth * 1.35, 150.0, sampleRate * 0.25),
                sampleRate);
            s.lastCoefficientUpdate = frameIndex_;
        }

        // Pitch trajectory for this segment.
        const double pitchSemis = exprPitchDeltaSemitones +
            seg.pitchStartSemitones +
            (seg.pitchEndSemitones - seg.pitchStartSemitones) * u;
        double f0 = basePitch * std::pow(2.0, pitchSemis / 12.0);
        f0 = clampDouble(f0, 55.0, 500.0);

        // Glottal source: asymmetric smooth flow derivative + separate shaped
        // aspiration; source params derive smoothly from smoothed voice_.
        const GlottalSourceParams glottalParams =
            GlottalSourceParams::fromVoice(sourceVoice);
        float aspiration = 0.0f;
        const float glottalSample =
            s.glottal.next(f0, sampleRate, glottalParams, &aspiration);
        const double cascadeIn =
            (static_cast<double>(glottalSample) * 20.0 +
             static_cast<double>(aspiration)) * s.voiced;
        double cascade = s.r1.process(cascadeIn);
        cascade = s.r2.process(cascade);
        cascade = s.r3.process(cascade);
        cascade = s.r4.process(cascade);
        // Approximate nasal coupling: low-frequency nasal pole branch driven
        // by the source plus reduced upper-tract energy (nasalization).
        const double nasalBranch =
            s.nasalRes.process(cascadeIn) * s.nasal * 0.85;
        // Lip radiation/high-pass approximation.
        double voicedOut = (cascade - 0.90 * s.previousCascade) * 0.65 *
                               (1.0 - 0.25 * s.nasal) +
                           nasalBranch;
        s.previousCascade = cascade;

        // Frication/burst/aspiration noise branch through a dedicated
        // bandpass resonator with place-dependent center/bandwidth.
        const double whiteNoise = static_cast<double>(unitNoise(s.noiseRng));
        double noiseFiltered = s.noiseRes.process(whiteNoise);
        double noiseHigh = s.noiseResHigh.process(whiteNoise);
        if (!std::isfinite(noiseFiltered)) noiseFiltered = 0.0;
        if (!std::isfinite(noiseHigh)) noiseHigh = 0.0;
        double noiseOut =
            (0.72 * noiseFiltered + 0.28 * noiseHigh + 0.08 * whiteNoise) *
            s.noise * 0.76;

        double sample = (voicedOut + noiseOut) * s.amplitude * exprAmpScale;
        // Utterance start/end fades and deterministic master gain.
        double fade = 1.0;
        if (fadeFrames > 1.0) {
            if (static_cast<double>(frameIndex_) < fadeFrames)
                fade *= smoothstep(static_cast<double>(frameIndex_) / fadeFrames);
            const double remaining =
                static_cast<double>(plan_.totalFrames - 1u - frameIndex_);
            if (remaining < fadeFrames)
                fade *= smoothstep(remaining / fadeFrames);
        }
        sample *= fade * masterGain;
        // DC blocker.
        const double dc = sample - s.dcX1 + 0.995 * s.dcY1;
        s.dcX1 = sample;
        s.dcY1 = dc;
        sample = dc;
        if (!std::isfinite(sample)) sample = 0.0;
        sample = outputLimit * std::tanh(sample / outputLimit);
        if (!std::isfinite(sample)) sample = 0.0;
        out[n] = static_cast<float>(std::clamp(sample, -1.0, 1.0));
        ++frameIndex_;
        ++rendered;
    }
    if (frameIndex_ >= static_cast<uint64_t>(plan_.totalFrames))
        finished_ = true;
    for (std::size_t n = rendered; n < frames; ++n) out[n] = 0.0f;
    lastBlockFrames_ = static_cast<uint32_t>(
        std::min<std::size_t>(rendered, 0xFFFFFFFFu));
    return rendered;
}

const FormantSynthesisPlan& FormantSynthesizer::plan() const { return plan_; }
const FormantVoice& FormantSynthesizer::voice() const { return voice_; }
const FormantVoice& FormantSynthesizer::targetVoice() const { return targetVoice_; }
const ExpressiveParams& FormantSynthesizer::expression() const {
    return expression_;
}
const ExpressiveParams& FormantSynthesizer::targetExpression() const {
    return targetExpression_;
}
const FormantSynthConfig& FormantSynthesizer::config() const { return config_; }
uint64_t FormantSynthesizer::renderedFrames() const { return frameIndex_; }
uint64_t FormantSynthesizer::totalFrames() const {
    return prepared_ ? static_cast<uint64_t>(plan_.totalFrames) : 0u;
}
std::size_t FormantSynthesizer::plannedSegments() const {
    return plan_.segments.size();
}
uint32_t FormantSynthesizer::lastBlockFramesRendered() const {
    return lastBlockFrames_;
}
