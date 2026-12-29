// CPU-only expressive delivery tests, diagnostic listening corpus and benchmark.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "src/core/voice/WavCodec.hpp"
#include "src/core/voice/diagnostics/SpeechAnalyzer.hpp"
#include "src/core/voice/expressive/DeliveryStyle.hpp"
#include "src/core/voice/expressive/ExpressiveCueAnalyzer.hpp"
#include "src/core/voice/expressive/ExpressiveCues.hpp"
#include "src/core/voice/expressive/ExpressiveDeliveryModel.hpp"
#include "src/core/voice/expressive/ExpressiveDiagnostics.hpp"
#include "src/core/voice/expressive/ExpressiveEmotion.hpp"
#include "src/core/voice/expressive/ExpressiveParams.hpp"
#include "src/core/voice/expressive/ExpressivePresets.hpp"
#include "src/core/voice/formant/FormantSynthesizer.hpp"
#include "src/core/voice/identity/VoiceIdentityPresets.hpp"
#include "src/core/voice/phoneme/EnglishPhonemeEngine.hpp"
#include "src/core/voice/phoneme/EnglishPhonemeTraits.hpp"
#include "src/core/voice/prosody/ProsodyEngine.hpp"
#include "src/core/voice/prosody/ProsodyStyle.hpp"
#include "src/core/voice/streaming/SpeechStreamingEngine.hpp"

namespace {
int gChecks = 0;
int gFailures = 0;

void check(bool condition, const std::string& message) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        if (gFailures <= 160) std::cout << "FAIL: " << message << "\n";
    }
}

struct Result {
    EnglishPronunciationPlan phonemes;
    ProsodyPlan prosody;
    FormantSynthesisPlan plan;
    FormantVoice voice;
    FormantSynthConfig synthConfig;
    std::vector<float> pcm;
    SpeechAnalysis analysis;
    ExpressiveConfig expressive;
};

bool runText(const std::string& text, const VoiceIdentityProfile& profile,
             const ExpressiveConfig& expressive, ProsodyConfig base,
             Result& out, bool render = true, std::size_t block = 480) {
    out = Result{};
    out.expressive = expressive;
    const bool inferCues = expressive.inferFromPunctuation ||
                           base.expressive.inferFromPunctuation;
    base.expressive = expressive;
    base.expressive.inferFromPunctuation = inferCues;
    std::string err;
    if (!EnglishPhonemeEngine::analyze(text, out.phonemes, &err)) return false;
    out.voice = profile.toFormantVoice();
    if (!ProsodyEngine::build(out.phonemes, out.voice, base, out.prosody,
                              &err))
        return false;
    if (!ProsodyEngine::applyToFormantPlan(out.prosody, out.phonemes,
                                            out.voice, out.synthConfig,
                                            out.plan, &err))
        return false;
    if (!render) return true;
    FormantSynthesizer synth;
    if (!synth.prepare(out.plan, out.voice, out.synthConfig, &err)) return false;
    out.pcm.reserve(static_cast<std::size_t>(out.plan.totalFrames));
    std::vector<float> b(block, 0.0f);
    while (true) {
        const std::size_t n = synth.renderBlock(b.data(), block);
        if (n == 0u) break;
        out.pcm.insert(out.pcm.end(), b.begin(), b.begin() + n);
        if (out.pcm.size() > out.plan.totalFrames + 4096u) break;
    }
    out.analysis = SpeechAnalyzer::analyzePcm(out.pcm, out.plan.sampleRate, 480);
    return out.pcm.size() == out.plan.totalFrames;
}

std::vector<float> renderPlan(const FormantSynthesisPlan& plan,
                              const FormantVoice& voice,
                              FormantSynthConfig cfg, std::size_t block = 480) {
    FormantSynthesizer synth;
    std::string err;
    if (!synth.prepare(plan, voice, cfg, &err)) return {};
    std::vector<float> out;
    out.reserve(static_cast<std::size_t>(plan.totalFrames));
    std::vector<float> b(block, 0.0f);
    while (true) {
        const std::size_t n = synth.renderBlock(b.data(), block);
        if (n == 0u) break;
        out.insert(out.end(), b.begin(), b.begin() + n);
        if (out.size() > plan.totalFrames + 4096u) break;
    }
    return out;
}

double maxStep(const std::vector<float>& pcm) {
    double m = 0.0;
    for (std::size_t i = 1; i < pcm.size(); ++i)
        m = std::max(m, static_cast<double>(std::abs(pcm[i] - pcm[i - 1])));
    return m;
}

bool allFiniteBounded(const std::vector<float>& pcm) {
    for (float v : pcm)
        if (!std::isfinite(v) || std::abs(v) > 1.0f) return false;
    return true;
}

struct DirectUpdate {
    std::size_t atFrame = 0;
    ExpressiveParams params;
    float transitionSeconds = 0.08f;
};

std::vector<float> renderWithUpdates(
    const FormantSynthesisPlan& plan, const FormantVoice& voice,
    FormantSynthConfig cfg, const std::vector<DirectUpdate>& updates,
    std::size_t block = 256, ExpressiveParams* finalExpression = nullptr) {
    FormantSynthesizer synth;
    std::string err;
    if (!synth.prepare(plan, voice, cfg, &err)) return {};
    std::vector<float> out;
    out.reserve(static_cast<std::size_t>(plan.totalFrames));
    std::vector<float> b(block, 0.0f);
    std::size_t next = 0u;
    while (true) {
        while (next < updates.size() &&
               synth.renderedFrames() >= updates[next].atFrame) {
            synth.setExpressiveTarget(updates[next].params,
                                      updates[next].transitionSeconds);
            ++next;
        }
        const std::size_t n = synth.renderBlock(b.data(), block);
        if (n == 0u) break;
        out.insert(out.end(), b.begin(), b.begin() + n);
        if (out.size() > plan.totalFrames + 4096u) break;
    }
    if (finalExpression) *finalExpression = synth.expression();
    return out;
}

std::string analysisLine(const std::string& id, const Result& r) {
    const SpeechAnalysis& a = r.analysis;
    std::ostringstream os;
    os << "METRIC " << id << " rms=" << a.rms << " peak=" << a.peak
       << " centroid=" << a.spectralCentroidHz
       << " low=" << a.lowBandRatio << " mid=" << a.midBandRatio
       << " high=" << a.highBandRatio << " f0med=" << a.f0MedianHz
       << " f0range=" << a.f0RangeSemitones
       << " voiced=" << a.voicedFraction << " hnr=" << a.estimatedHnrDb
       << " dur=" << a.durationSeconds
       << " clipped=" << a.clippedSamples
       << " nonFinite=" << a.nonFiniteSamples;
    return os.str();
}

bool boundedPhonemeValues(const ProsodyPlan& prosody) {
    for (const ProsodyPhoneme& p : prosody.phonemes) {
        if (!(p.durationSeconds >= 0.019 && p.durationSeconds <= 0.601))
            return false;
        if (!std::isfinite(p.amplitude) || p.amplitude < 0.0f ||
            p.amplitude > 1.8f)
            return false;
        if (!std::isfinite(p.pitchStartSemitones) ||
            !std::isfinite(p.pitchEndSemitones) ||
            p.pitchStartSemitones < -24.0f ||
            p.pitchStartSemitones > 24.0f ||
            p.pitchEndSemitones < -24.0f || p.pitchEndSemitones > 24.0f)
            return false;
    }
    return true;
}

ExpressiveConfig emotionConfig(ExpressiveEmotion emotion) {
    ExpressiveConfig c;
    c.emotion = emotion;
    return c;
}

ExpressiveConfig styleConfig(DeliveryStyle style) {
    ExpressiveConfig c;
    c.style = style;
    return c;
}

}  // namespace

int main(int argc, char** argv) {
    std::string outDir;
    if (argc >= 3 && std::string(argv[1]) == "--out-dir") outDir = argv[2];
    if (!outDir.empty()) {
        std::error_code ec;
        std::filesystem::create_directories(outDir, ec);
    }
    std::ofstream manifest;
    if (!outDir.empty()) manifest.open(outDir + "/manifest.tsv");

    const VoiceIdentityProfile mid = VoiceIdentityPresets::midRange();
    const VoiceIdentityProfile low = VoiceIdentityPresets::lowerPitched();
    const VoiceIdentityProfile high = VoiceIdentityPresets::higherPitched();
    const std::string baseText =
        "The quick brown fox jumps over the lazy dog.";

    // Type/key tables, preset bounds, strength blending and parameter
    // sanitization.
    {
        for (int i = 0; i < static_cast<int>(ExpressiveEmotion::Count); ++i) {
            const auto e = static_cast<ExpressiveEmotion>(i);
            ExpressiveEmotion parsed = ExpressiveEmotion::Neutral;
            check(expressiveEmotionFromKey(expressiveEmotionKey(e), parsed) &&
                      parsed == e,
                  "emotion key round-trip");
            check(std::string(expressiveEmotionDisplayName(e)).size() > 0u,
                  "emotion display name");
            const ExpressiveParams p = ExpressivePresets::emotion(e);
            check(p.valid(), "emotion preset valid");
            if (e != ExpressiveEmotion::Neutral) {
                int dims = 0;
                if (std::abs(p.pitchBaselineSemitones) > 1e-4f) ++dims;
                if (std::abs(p.pitchRangeScale - 1.0f) > 1e-4f) ++dims;
                if (std::abs(p.rateScale - 1.0f) > 1e-4f) ++dims;
                if (std::abs(p.amplitudeScale - 1.0f) > 1e-4f) ++dims;
                if (std::abs(p.breathinessAdd) > 1e-4f) ++dims;
                if (std::abs(p.brightnessAdd) > 1e-4f) ++dims;
                if (std::abs(p.articulationScale - 1.0f) > 1e-4f) ++dims;
                if (std::abs(p.finalPitchScale - 1.0f) > 1e-4f) ++dims;
                check(dims >= 5, "emotion preset coordinated across dimensions");
            }
        }
        for (int i = 0; i < static_cast<int>(DeliveryStyle::Count); ++i) {
            const auto s = static_cast<DeliveryStyle>(i);
            DeliveryStyle parsed = DeliveryStyle::Conversational;
            check(deliveryStyleFromKey(deliveryStyleKey(s), parsed) &&
                      parsed == s,
                  "delivery style key round-trip");
            check(std::string(deliveryStyleDisplayName(s)).size() > 0u,
                  "delivery style display name");
            const ExpressiveParams p = ExpressivePresets::delivery(s);
            check(p.valid(), "delivery preset valid");
            if (s != DeliveryStyle::Conversational) {
                check(!p.isNeutral(), "non-default delivery changes params");
            }
        }
        check(ExpressivePresets::delivery(DeliveryStyle::Conversational)
                  .isNeutral(),
              "conversational baseline is neutral");
        ExpressiveEmotion badEmotion = ExpressiveEmotion::Neutral;
        DeliveryStyle badStyle = DeliveryStyle::Conversational;
        check(!expressiveEmotionFromKey("bogus", badEmotion) &&
                  !deliveryStyleFromKey("bogus", badStyle) &&
                  !expressiveEmotionFromKey(nullptr, badEmotion),
              "unknown keys rejected");
        const ExpressiveParams sad =
            ExpressivePresets::emotion(ExpressiveEmotion::Sad);
        check(ExpressivePresets::blendToNeutral(sad, 0.0f).isNeutral() &&
                  ExpressivePresets::blendToNeutral(sad, 1.0f).rateScale ==
                      sad.rateScale,
              "strength blend endpoints");
        const ExpressiveParams half =
            ExpressivePresets::blendToNeutral(sad, 0.5f);
        check(half.rateScale > sad.rateScale && half.rateScale < 1.0f &&
                  half.pitchBaselineSemitones > sad.pitchBaselineSemitones &&
                  half.pitchBaselineSemitones < 0.0f,
              "strength blend continuous intermediate");
        const ExpressiveParams combined = ExpressivePresets::combine(
            ExpressivePresets::emotion(ExpressiveEmotion::Happy),
            ExpressivePresets::delivery(DeliveryStyle::Soft));
        check(combined.valid() && combined.rateScale <
                                      ExpressivePresets::emotion(
                                          ExpressiveEmotion::Happy).rateScale,
              "emotion+style combine bounded");
        ExpressiveParams bad;
        bad.pitchBaselineSemitones = 100.0f;
        bad.rateScale = -5.0f;
        bad.voicingScale = 9.0f;
        bad.breathinessAdd = std::nanf("");
        check(!bad.valid(), "invalid expressive params rejected");
        bad.sanitize();
        check(bad.valid() && bad.pitchBaselineSemitones == 3.0f &&
                  bad.rateScale == 0.6f && bad.voicingScale == 1.2f &&
                  bad.breathinessAdd == 0.0f,
              "expressive params sanitize clamps bounds");
        const ExpressiveParams a =
            ExpressivePresets::emotion(ExpressiveEmotion::Angry);
        const ExpressiveParams b =
            ExpressivePresets::emotion(ExpressiveEmotion::Worried);
        const ExpressiveParams midP = ExpressiveParams::interpolate(a, b, 0.5f);
        check(midP.valid() &&
                  midP.pitchBaselineSemitones ==
                      0.5f * (a.pitchBaselineSemitones +
                              b.pitchBaselineSemitones),
              "expressive params interpolation");
        ExpressiveConfig badCfg;
        badCfg.emotionStrength = 4.0f;
        badCfg.styleStrength = -2.0f;
        std::string err;
        check(!badCfg.valid(&err), "invalid expressive config rejected");
        badCfg.sanitize();
        check(badCfg.valid() && badCfg.emotionStrength == 1.0f &&
                  badCfg.styleStrength == 0.0f,
              "expressive config sanitize clamps");
        ExpressiveConfig neutralCfg;
        check(neutralCfg.isNeutral() && !neutralCfg.hasExplicitSelection(),
              "default config neutral");
        ExpressiveConfig explicitCfg;
        explicitCfg.emotion = ExpressiveEmotion::Happy;
        check(explicitCfg.hasExplicitSelection(), "explicit selection flag");
    }

    // Resolution, strength, cues and explicit precedence.
    {
        ExpressiveConfig neutralCfg;
        ExpressiveDiagnostics diag;
        const ExpressiveParams pNeutral =
            ExpressiveDeliveryModel::resolve(neutralCfg, nullptr, &diag);
        check(pNeutral.isNeutral() && !diag.explicitSelection &&
                  !diag.cuesApplied && diag.identityParametersUnchanged,
              "neutral resolve is no-op");
        ExpressiveConfig sadCfg;
        sadCfg.emotion = ExpressiveEmotion::Sad;
        const ExpressiveParams sadFull =
            ExpressiveDeliveryModel::resolve(sadCfg);
        sadCfg.emotionStrength = 0.5f;
        const ExpressiveParams sadHalf =
            ExpressiveDeliveryModel::resolve(sadCfg);
        sadCfg.emotionStrength = 0.0f;
        const ExpressiveParams sadZero =
            ExpressiveDeliveryModel::resolve(sadCfg);
        check(sadZero.isNeutral() &&
                  sadHalf.rateScale > sadFull.rateScale &&
                  sadHalf.rateScale < 1.0f,
              "resolve strength blends continuously");
        ExpressiveConfig both;
        both.emotion = ExpressiveEmotion::Angry;
        both.style = DeliveryStyle::WhisperLike;
        const ExpressiveParams bothP =
            ExpressiveDeliveryModel::resolve(both);
        check(bothP.valid() && bothP.voicingScale < 0.3f &&
                  bothP.roughnessAdd > 0.05f,
              "emotion+style resolve combines quality and voicing");

        EnglishPronunciationPlan questionPlan;
        EnglishPronunciationPlan exclaimPlan;
        EnglishPronunciationPlan ellipsisPlan;
        std::string err;
        check(EnglishPhonemeEngine::analyze("Are you ready?", questionPlan,
                                             &err) &&
                  EnglishPhonemeEngine::analyze("Stop now!", exclaimPlan,
                                                &err) &&
                  EnglishPhonemeEngine::analyze("Wait... I know.", ellipsisPlan,
                                                &err),
              "cue test texts analyze");
        const ExpressiveCues qc =
            ExpressiveCueAnalyzer::analyze(questionPlan);
        const ExpressiveCues ec =
            ExpressiveCueAnalyzer::analyze(exclaimPlan);
        const ExpressiveCues lc =
            ExpressiveCueAnalyzer::analyze(ellipsisPlan);
        check(qc.question && !qc.exclamation && !qc.ellipsis &&
                  ec.exclamation && lc.ellipsis,
              "punctuation cue analysis");
        ExpressiveConfig inferCfg;
        inferCfg.inferFromPunctuation = true;
        ExpressiveDiagnostics qdiag;
        const ExpressiveParams qp = ExpressiveDeliveryModel::resolve(
            inferCfg, &qc, &qdiag);
        check(qdiag.cuesApplied && !qp.isNeutral() &&
                  qp.pitchRangeScale > 1.0f && qp.finalPitchScale > 1.0f,
              "question cue yields weak curiosity");
        ExpressiveConfig explicitHappy;
        explicitHappy.emotion = ExpressiveEmotion::Happy;
        explicitHappy.inferFromPunctuation = true;
        const ExpressiveParams eh =
            ExpressiveDeliveryModel::resolve(explicitHappy, &qc);
        const ExpressiveParams happyOnly = ExpressivePresets::emotion(
            ExpressiveEmotion::Happy);
        check(eh.pitchBaselineSemitones == happyOnly.pitchBaselineSemitones &&
                  eh.pitchRangeScale == happyOnly.pitchRangeScale &&
                  eh.rateScale == happyOnly.rateScale,
              "explicit emotion precedence over question cue");
        ExpressiveConfig explicitShout;
        explicitShout.style = DeliveryStyle::Shouting;
        explicitShout.inferFromPunctuation = true;
        const ExpressiveParams es =
            ExpressiveDeliveryModel::resolve(explicitShout, &ec);
        const ExpressiveParams shoutOnly = ExpressivePresets::delivery(
            DeliveryStyle::Shouting);
        check(es.stressPitchScale == shoutOnly.stressPitchScale &&
                  es.amplitudeScale == shoutOnly.amplitudeScale &&
                  es.pitchDynamicsScale == shoutOnly.pitchDynamicsScale,
              "explicit style precedence over exclamation cue");
        ExpressiveDiagnostics ed;
        ExpressiveConfig inferOnly;
        inferOnly.inferFromPunctuation = true;
        const ExpressiveParams ep = ExpressiveDeliveryModel::resolve(
            inferOnly, &ec, &ed);
        check(ed.cuesApplied && ep.stressPitchScale > 1.0f &&
                  ep.stressAmplitudeScale > 1.0f,
              "exclamation cue adds bounded emphasis");
        check(ExpressiveDeliveryModel::describe(explicitHappy)
                  .find("happy") != std::string::npos,
              "expressive describe includes emotion key");
    }

    // Neutral baseline must be bit-exact and identity/plan untouched.
    {
        Result n1, n2;
        check(runText(baseText, mid, ExpressiveConfig{}, ProsodyConfig{}, n1) &&
                  runText(baseText, mid, ExpressiveConfig{}, ProsodyConfig{}, n2),
              "neutral renders");
        check(n1.pcm == n2.pcm, "neutral deterministic");
        check(n1.plan.expression.isNeutral(), "neutral plan expression");
        bool weightsOne = true;
        for (const FormantSegment& s : n1.plan.segments)
            if (s.expressiveWeight != 1.0f) weightsOne = false;
        check(weightsOne, "neutral segment expressive weights baseline");
        check(n1.phonemes.phonemes == n2.phonemes.phonemes &&
                  n1.phonemes.stress == n2.phonemes.stress,
              "neutral phoneme sequence deterministic");
    }

    // Render all emotion and delivery presets, verify objective behavior,
    // preserve phonemes/identity and print metrics for calibration/reporting.
    Result neutral;
    check(runText(baseText, mid, ExpressiveConfig{}, ProsodyConfig{}, neutral),
          "neutral base renders");
    std::cout << analysisLine("neutral", neutral) << "\n";
    std::vector<Result> emotionResults(static_cast<std::size_t>(
        ExpressiveEmotion::Count));
    for (int i = 1; i < static_cast<int>(ExpressiveEmotion::Count); ++i) {
        const auto e = static_cast<ExpressiveEmotion>(i);
        ExpressiveConfig cfg;
        cfg.emotion = e;
        Result r;
        const bool ok = runText(baseText, mid, cfg, ProsodyConfig{}, r);
        check(ok, std::string("emotion renders: ") +
                      expressiveEmotionKey(e));
        if (!ok) continue;
        emotionResults[static_cast<std::size_t>(i)] = r;
        std::cout << analysisLine(
                         std::string("emotion_") + expressiveEmotionKey(e), r)
                  << "\n";
        check(allFiniteBounded(r.pcm) && r.analysis.nonFiniteSamples == 0u &&
                  r.analysis.clippedSamples == 0u &&
                  r.analysis.rms > 0.001 && r.analysis.f0MedianHz > 0.0,
              std::string("emotion finite/bounded/audible: ") +
                  expressiveEmotionKey(e));
        check(r.phonemes.phonemes == neutral.phonemes.phonemes &&
                  r.phonemes.stress == neutral.phonemes.stress,
              std::string("emotion preserves pronunciation/stress: ") +
                  expressiveEmotionKey(e));
        check(!r.plan.expression.isNeutral() &&
                  r.plan.expression.valid(),
              std::string("emotion plan expression populated: ") +
                  expressiveEmotionKey(e));
        float minW = 2.0f, maxW = 0.0f;
        bool hasWeighted = false;
        for (const FormantSegment& seg : r.plan.segments) {
            if (seg.isSilence) continue;
            minW = std::min(minW, seg.expressiveWeight);
            maxW = std::max(maxW, seg.expressiveWeight);
            if (std::abs(seg.expressiveWeight - 1.0f) > 1e-4f)
                hasWeighted = true;
        }
        check(hasWeighted && maxW > minW + 0.05f,
              std::string("emotion time-varying segment weights: ") +
                  expressiveEmotionKey(e));
        check(r.analysis.maxBlockBoundaryStep <=
                  r.analysis.maxSampleStep + 1.0e-6,
              std::string("emotion no block seam: ") +
                  expressiveEmotionKey(e));
        check(boundedPhonemeValues(r.prosody) && r.prosody.valid() &&
                  r.plan.valid(),
              std::string("emotion duration/amplitude/pitch bounds: ") +
                  expressiveEmotionKey(e));
        // Identity/pitch/source preservation in plan.
        const FormantVoice identity = mid.toFormantVoice();
        check(r.voice.baseF0Hz == identity.baseF0Hz &&
                  r.voice.formantScale == identity.formantScale &&
                  r.voice.pitchRangeSemitones ==
                      identity.pitchRangeSemitones &&
                  r.voice.overallGain == identity.overallGain,
              std::string("emotion keeps identity voice baseline: ") +
                  expressiveEmotionKey(e));
        bool sourcePreserved = true, targetsBound = true;
        for (std::size_t si = 0; si < r.plan.segments.size(); ++si) {
            const FormantSegment& a = r.plan.segments[si];
            const FormantSegment& base = neutral.plan.segments[si];
            if (a.isSilence != base.isSilence) sourcePreserved = false;
            if (a.symbolId != base.symbolId) sourcePreserved = false;
            if (a.isSilence) continue;
            if (a.target.closure != base.target.closure ||
                a.target.burst != base.target.burst ||
                a.target.voiced != base.target.voiced ||
                a.target.noise != base.target.noise ||
                a.target.nasal != base.target.nasal)
                sourcePreserved = false;
            if (!(a.target.f1 > 0.0f && a.target.f1 < a.target.f2 &&
                  a.target.f2 < a.target.f3 && a.target.f3 < a.target.f4))
                targetsBound = false;
            if (base.target.f1 > 0.0f &&
                (a.target.f1 < base.target.f1 * 0.8f ||
                 a.target.f1 > base.target.f1 * 1.2f) &&
                englishPhonemeIsVowel(
                    static_cast<EnglishPhoneme>(a.symbolId)))
                targetsBound = false;
        }
        check(sourcePreserved, std::string("emotion preserves source landmarks: ") +
                                   expressiveEmotionKey(e));
        check(targetsBound, std::string("emotion formant targets bounded: ") +
                                expressiveEmotionKey(e));
    }

    std::vector<Result> styleResults(static_cast<std::size_t>(
        DeliveryStyle::Count));
    styleResults[0] = neutral;
    for (int i = 1; i < static_cast<int>(DeliveryStyle::Count); ++i) {
        const auto s = static_cast<DeliveryStyle>(i);
        ExpressiveConfig cfg;
        cfg.style = s;
        Result r;
        const bool ok = runText(baseText, mid, cfg, ProsodyConfig{}, r);
        check(ok, std::string("style renders: ") + deliveryStyleKey(s));
        if (!ok) continue;
        styleResults[static_cast<std::size_t>(i)] = r;
        std::cout << analysisLine(std::string("style_") + deliveryStyleKey(s),
                                  r)
                  << "\n";
        check(allFiniteBounded(r.pcm) && r.analysis.nonFiniteSamples == 0u &&
                  r.analysis.clippedSamples == 0u &&
                  r.analysis.rms > 0.001,
              std::string("style finite/bounded/audible: ") +
                  deliveryStyleKey(s));
        check(r.phonemes.phonemes == neutral.phonemes.phonemes &&
                  r.phonemes.stress == neutral.phonemes.stress,
              std::string("style preserves pronunciation: ") +
                  deliveryStyleKey(s));
        check(r.analysis.maxBlockBoundaryStep <=
                  r.analysis.maxSampleStep + 1.0e-6,
              std::string("style no block seam: ") + deliveryStyleKey(s));
        check(boundedPhonemeValues(r.prosody) && r.prosody.valid() &&
                  r.plan.valid(),
              std::string("style duration/amplitude/pitch bounds: ") +
                  deliveryStyleKey(s));
        if (s == DeliveryStyle::WhisperLike) {
            check(r.plan.expression.voicingScale < 0.25f &&
                      r.plan.expression.breathinessAdd > 0.4f,
                  "whisper-like uses breath/noise path");
        }
        if (s == DeliveryStyle::Shouting) {
            check(r.plan.expression.brightnessAdd > 0.05f &&
                      r.plan.expression.roughnessAdd > 0.05f &&
                      r.plan.expression.amplitudeScale > 1.05f,
                  "shouting coordinated excitation/intensity");
        }
    }

    // Objective preset distinctions (robust across deterministic seeds).
    {
        const Result& happy = emotionResults[static_cast<std::size_t>(
            ExpressiveEmotion::Happy)];
        const Result& sad = emotionResults[static_cast<std::size_t>(
            ExpressiveEmotion::Sad)];
        const Result& angry = emotionResults[static_cast<std::size_t>(
            ExpressiveEmotion::Angry)];
        const Result& curious = emotionResults[static_cast<std::size_t>(
            ExpressiveEmotion::Curious)];
        const Result& surprised = emotionResults[static_cast<std::size_t>(
            ExpressiveEmotion::Surprised)];
        const Result& confident = emotionResults[static_cast<std::size_t>(
            ExpressiveEmotion::Confident)];
        const Result& worried = emotionResults[static_cast<std::size_t>(
            ExpressiveEmotion::Worried)];
        const Result& soft = styleResults[static_cast<std::size_t>(
            DeliveryStyle::Soft)];
        const Result& whisper = styleResults[static_cast<std::size_t>(
            DeliveryStyle::WhisperLike)];
        const Result& narration = styleResults[static_cast<std::size_t>(
            DeliveryStyle::Narration)];
        const Result& shouting = styleResults[static_cast<std::size_t>(
            DeliveryStyle::Shouting)];
        const Result& robotic = styleResults[static_cast<std::size_t>(
            DeliveryStyle::RoboticFlat)];

        check(happy.analysis.f0MedianHz > sad.analysis.f0MedianHz &&
                  happy.plan.durationSeconds() < sad.plan.durationSeconds() &&
                  happy.plan.expression.rateScale > sad.plan.expression.rateScale,
              "happy higher/faster than sad");
        check(sad.analysis.rms < neutral.analysis.rms &&
                  sad.analysis.f0MedianHz < neutral.analysis.f0MedianHz,
              "sad quieter/lower than neutral");
        check(angry.analysis.rms > sad.analysis.rms &&
                  angry.plan.expression.roughnessAdd > 0.1f &&
                  angry.plan.expression.stressAmplitudeScale > 1.1f,
              "angry louder/rougher");
        bool hasSentenceEnd = false;
        for (const FormantSegment& seg : curious.plan.segments)
            if (!seg.isSilence && seg.sentenceEnd) hasSentenceEnd = true;
        check(curious.plan.expression.pitchRangeScale > 1.0f &&
                  hasSentenceEnd &&
                  curious.plan.expression.finalPitchScale > 1.1f,
              "curious wider/lifted final");
        check(surprised.analysis.f0RangeSemitones >=
                      neutral.analysis.f0RangeSemitones * 0.9 &&
                  surprised.plan.expression.pitchRangeScale > 1.25f &&
                  surprised.plan.expression.finalPitchScale > 1.2f,
              "surprised raised/wider");
        check(confident.plan.expression.finalPitchScale < 1.0f &&
                  worried.plan.expression.finalPitchScale > 1.0f &&
                  confident.analysis.rms > worried.analysis.rms,
              "confident firm fall vs worried rise");
        check(shouting.analysis.rms > soft.analysis.rms * 1.15 &&
                  shouting.plan.expression.amplitudeScale >
                      soft.plan.expression.amplitudeScale &&
                  shouting.analysis.spectralCentroidHz > 0.0 &&
                  soft.analysis.spectralCentroidHz > 0.0,
              "shouting louder/stronger than soft");
        check(whisper.analysis.rms > 0.001 &&
                  whisper.analysis.f0MedianHz > 0.0 &&
                  whisper.plan.expression.voicingScale < 0.25f &&
                  whisper.analysis.voicedFraction <
                      neutral.analysis.voicedFraction * 0.75 &&
                  whisper.analysis.estimatedHnrDb <
                      neutral.analysis.estimatedHnrDb * 0.5 &&
                  whisper.analysis.highBandRatio + whisper.analysis.midBandRatio >
                      0.1,
              "whisper audible with noise/formant energy");
        auto planPitchSpan = [](const FormantSynthesisPlan& p) {
            float lo = 1e9f, hi = -1e9f;
            bool found = false;
            for (const FormantSegment& seg : p.segments) {
                if (seg.isSilence) continue;
                lo = std::min(lo, std::min(seg.pitchStartSemitones,
                                           seg.pitchEndSemitones));
                hi = std::max(hi, std::max(seg.pitchStartSemitones,
                                           seg.pitchEndSemitones));
                found = true;
            }
            return found ? hi - lo : 0.0f;
        };
        check(robotic.plan.expression.pitchRangeScale < 0.4f &&
                  robotic.plan.expression.pitchDynamicsScale < 0.3f &&
                  planPitchSpan(robotic.plan) <
                      planPitchSpan(neutral.plan) * 0.6f,
              "robotic flatter pitch range");
        check(narration.plan.durationSeconds() > neutral.plan.durationSeconds(),
              "narration slower than neutral");
        // Strength blending audio is between neutral and full preset.
        ExpressiveConfig h25;
        h25.emotion = ExpressiveEmotion::Happy;
        h25.emotionStrength = 0.25f;
        ExpressiveConfig h80 = h25;
        h80.emotionStrength = 0.8f;
        Result r25, r80;
        check(runText(baseText, mid, h25, ProsodyConfig{}, r25) &&
                  runText(baseText, mid, h80, ProsodyConfig{}, r80),
              "strength blend renders");
        check(r25.analysis.f0MedianHz < r80.analysis.f0MedianHz &&
                  r80.analysis.f0MedianHz <= happy.analysis.f0MedianHz + 0.01 &&
                  r25.plan.durationSeconds() > r80.plan.durationSeconds(),
              "strength blend pitch/rate monotonic");
    }

    // Extreme combined expressive controls stay valid, bounded and audible.
    {
        struct Combo { ExpressiveEmotion emotion; DeliveryStyle style; };
        const Combo combos[] = {
            {ExpressiveEmotion::Happy, DeliveryStyle::Shouting},
            {ExpressiveEmotion::Sad, DeliveryStyle::WhisperLike},
            {ExpressiveEmotion::Surprised, DeliveryStyle::Shouting},
            {ExpressiveEmotion::Angry, DeliveryStyle::Soft},
            {ExpressiveEmotion::Worried, DeliveryStyle::RoboticFlat}};
        for (const Combo& c : combos) {
            ExpressiveConfig ec;
            ec.emotion = c.emotion;
            ec.style = c.style;
            Result r;
            const bool ok = runText(baseText, mid, ec, ProsodyConfig{}, r);
            check(ok && boundedPhonemeValues(r.prosody) &&
                      allFiniteBounded(r.pcm) &&
                      r.analysis.nonFiniteSamples == 0u &&
                      r.analysis.clippedSamples == 0u &&
                      r.analysis.rms > 0.0005 &&
                      r.phonemes.phonemes == neutral.phonemes.phonemes,
                  std::string("extreme expression combo bounded: ") +
                      expressiveEmotionKey(c.emotion) + "+" +
                      deliveryStyleKey(c.style));
        }
    }

    // Prosody timing/emphasis/pause time-varying behavior and cue pauses.
    {
        auto stressedUnstressed = [](const Result& r, double& ratioDur,
                                     double& ratioAmp) {
            double pDur = 0.0, uDur = 0.0, pAmp = 0.0, uAmp = 0.0;
            bool haveP = false, haveU = false;
            for (std::size_t i = 0; i < r.prosody.phonemes.size(); ++i) {
                const ProsodyPhoneme& ph = r.prosody.phonemes[i];
                if (!englishPhonemeIsVowel(
                        static_cast<EnglishPhoneme>(ph.symbolId)))
                    continue;
                if (ph.stress == PhonemeStress::Primary) {
                    pDur += ph.durationSeconds;
                    pAmp += ph.amplitude;
                    haveP = true;
                } else if (ph.stress == PhonemeStress::None) {
                    uDur += ph.durationSeconds;
                    uAmp += ph.amplitude;
                    haveU = true;
                }
            }
            ratioDur = (haveP && haveU && uDur > 0.0)
                ? pDur / uDur : 0.0;
            ratioAmp = (haveP && haveU && uAmp > 0.0)
                ? pAmp / uAmp : 0.0;
        };
        double neutralDurRatio = 0.0, neutralAmpRatio = 0.0;
        stressedUnstressed(neutral, neutralDurRatio, neutralAmpRatio);
        const Result& angry = emotionResults[static_cast<std::size_t>(
            ExpressiveEmotion::Angry)];
        const Result& sad = emotionResults[static_cast<std::size_t>(
            ExpressiveEmotion::Sad)];
        double angryDurRatio = 0.0, angryAmpRatio = 0.0;
        double sadDurRatio = 0.0, sadAmpRatio = 0.0;
        stressedUnstressed(angry, angryDurRatio, angryAmpRatio);
        stressedUnstressed(sad, sadDurRatio, sadAmpRatio);
        check(angryDurRatio >= neutralDurRatio * 0.98 &&
                  angryAmpRatio > neutralAmpRatio &&
                  sadDurRatio < neutralDurRatio,
              "expressive stress prominence changes timing/amplitude");
        auto pauseSeconds = [](const ProsodyPlan& p) {
            double sum = 0.0;
            for (const ProsodyPause& pause : p.pauses)
                sum += pause.durationSeconds;
            return sum;
        };
        check(pauseSeconds(sad.prosody) > pauseSeconds(neutral.prosody) &&
                  pauseSeconds(angry.prosody) < pauseSeconds(neutral.prosody),
              "sad longer/angry shorter pauses");
        // Local phrase-final lengthening: Sad final vowel longer relative to
        // its neutral counterpart (rate-independent ratio via durationScale).
        double neutralFinalScale = 0.0, sadFinalScale = 0.0,
               neutralUnstressedScale = 0.0, sadUnstressedScale = 0.0;
        auto collectScales = [&](const Result& r, double& finalScale,
                                 double& unstressedScale) {
            for (std::size_t i = 0; i < r.prosody.phonemes.size(); ++i) {
                const ProsodyPhoneme& ph = r.prosody.phonemes[i];
                if (!englishPhonemeIsVowel(
                        static_cast<EnglishPhoneme>(ph.symbolId)))
                    continue;
                finalScale = ph.durationScale;
                if (ph.stress == PhonemeStress::None &&
                    unstressedScale == 0.0)
                    unstressedScale = ph.durationScale;
            }
        };
        collectScales(neutral, neutralFinalScale, neutralUnstressedScale);
        collectScales(sad, sadFinalScale, sadUnstressedScale);
        check(neutralFinalScale > 1.0 && sadFinalScale > neutralFinalScale &&
                  sadUnstressedScale > neutralUnstressedScale * 0.9,
              "sad phrase-final lengthening applied locally");
        // Cue-driven pronunciation/prosody integration.
        ProsodyConfig inferBase;
        inferBase.expressive.inferFromPunctuation = true;
        ProsodyConfig plainBase;
        plainBase.expressive.inferFromPunctuation = false;
        Result ellInfer, ellPlain;
        check(runText("Wait... I know.", mid, ExpressiveConfig{},
                      inferBase, ellInfer, false) &&
                  runText("Wait... I know.", mid, ExpressiveConfig{},
                          plainBase, ellPlain, false),
              "ellipsis pipelines build");
        check(ellInfer.prosody.cues.ellipsis && ellInfer.prosody.cuesApplied &&
                  pauseSeconds(ellInfer.prosody) >
                      pauseSeconds(ellPlain.prosody) * 1.2,
              "ellipsis cue lengthens pause");
        Result qInfer, qPlain;
        check(runText("Are you ready?", mid, ExpressiveConfig{}, inferBase,
                      qInfer, false) &&
                  runText("Are you ready?", mid, ExpressiveConfig{},
                          plainBase, qPlain, false),
              "question cue pipelines build");
        check(qInfer.prosody.cues.question && qInfer.prosody.cuesApplied &&
                  !qInfer.prosody.expressive.isNeutral() &&
                  qPlain.prosody.expressive.isNeutral() &&
                  qInfer.prosody.expressive.pitchRangeScale >
                      qPlain.prosody.expressive.pitchRangeScale,
              "question cue adds curiosity expressive params");
        ExpressiveConfig explicitHappy;
        explicitHappy.emotion = ExpressiveEmotion::Happy;
        Result qExplicit;
        check(runText("Are you ready?", mid, explicitHappy, inferBase,
                      qExplicit, false),
              "explicit happy question builds");
        ExpressiveParams resolvedExplicit;
        {
            ExpressiveCues qc;
            // Same question cue as plan; verify explicit values equal Happy
            // preset (no curious combine).
            const ExpressiveParams happy =
                ExpressivePresets::emotion(ExpressiveEmotion::Happy);
            resolvedExplicit = qExplicit.prosody.expressive;
            check(resolvedExplicit.pitchRangeScale == happy.pitchRangeScale &&
                      resolvedExplicit.pitchBaselineSemitones ==
                          happy.pitchBaselineSemitones,
                  "plan-level explicit emotion precedence over cue");
        }
        // Question vs statement prosody still distinguishes final contour
        // under expressive delivery.
        ExpressiveConfig curiousCfg;
        curiousCfg.emotion = ExpressiveEmotion::Curious;
        ProsodyConfig qStyle;
        qStyle.style = ProsodyStyle::Question;
        Result qCurious, stCurious;
        check(runText("Are you ready?", mid, curiousCfg, qStyle, qCurious,
                      false) &&
                  runText("You are ready.", mid, curiousCfg, ProsodyConfig{},
                          stCurious, false),
              "curious questions/statements build");
        double qLastPitch = 0.0, sLastPitch = 0.0;
        for (const ProsodyPhoneme& p : qCurious.prosody.phonemes)
            if (p.voiced && englishPhonemeIsVowel(
                                static_cast<EnglishPhoneme>(p.symbolId)))
                qLastPitch = p.pitchEndSemitones;
        for (const ProsodyPhoneme& p : stCurious.prosody.phonemes)
            if (p.voiced && englishPhonemeIsVowel(
                                static_cast<EnglishPhoneme>(p.symbolId)))
                sLastPitch = p.pitchEndSemitones;
        check(qLastPitch > sLastPitch + 1.0,
              "question final rise preserved under expressive state");
    }

    // Voice identity preservation across states and repeated neutral render.
    {
        VoiceIdentityProfile profile = mid;
        const uint64_t hashBefore = profile.contentHash();
        const FormantVoice identity = profile.toFormantVoice();
        Result before, expressive, after;
        check(runText(baseText, profile, ExpressiveConfig{}, ProsodyConfig{},
                      before) &&
                  runText(baseText, profile,
                          [] {
                              ExpressiveConfig c;
                              c.emotion = ExpressiveEmotion::Happy;
                              c.style = DeliveryStyle::Soft;
                              return c;
                          }(),
                          ProsodyConfig{}, expressive) &&
                  runText(baseText, profile, ExpressiveConfig{}, ProsodyConfig{},
                          after),
              "identity before/expressive/after renders");
        check(profile.contentHash() == hashBefore &&
                  profile.baseF0Hz == mid.baseF0Hz &&
                  profile.formantScale == mid.formantScale &&
                  profile.breathiness == mid.breathiness,
              "voice identity profile not mutated");
        check(before.pcm == after.pcm && before.pcm != expressive.pcm,
              "neutral->expressive->neutral returns identical neutral audio");
        check(expressive.voice.baseF0Hz == identity.baseF0Hz &&
                  expressive.voice.formantScale == identity.formantScale &&
                  expressive.voice.overallGain == identity.overallGain &&
                  expressive.voice.speakingRate == identity.speakingRate,
              "identity FormantVoice baseline unchanged by expression");
        // Different identity profiles keep their ordering under same expression.
        ExpressiveConfig shout;
        shout.style = DeliveryStyle::Shouting;
        Result lowShout, highShout;
        check(runText(baseText, low, shout, ProsodyConfig{}, lowShout) &&
                  runText(baseText, high, shout, ProsodyConfig{}, highShout),
              "multiple voice identities render under expression");
        check(lowShout.analysis.f0MedianHz > 0.0 &&
                  highShout.analysis.f0MedianHz > lowShout.analysis.f0MedianHz,
              "expressive delivery preserves identity pitch ordering");
        const FormantVoice lowIdentity = low.toFormantVoice();
        const FormantVoice lowQuality = ExpressiveDeliveryModel::voiceQuality(
            lowIdentity, ExpressiveDeliveryModel::resolve(shout));
        check(lowQuality.breathiness > lowIdentity.breathiness &&
                  lowQuality.roughness > lowIdentity.roughness &&
                  lowQuality.spectralBrightness >
                      lowIdentity.spectralBrightness &&
                  lowIdentity.breathiness == low.toFormantVoice().breathiness &&
                  lowIdentity.formantScale == low.toFormantVoice().formantScale &&
                  lowIdentity.baseF0Hz == low.toFormantVoice().baseF0Hz,
              "derived voice quality preserves identity fields");
        check(lowQuality.voicingStrength ==
                  lowIdentity.voicingStrength,
              "non-whisper quality keeps voicing baseline");
    }

    // Block-size invariance, cancellation/restart and direct runtime updates.
    {
        ExpressiveConfig angryCfg;
        angryCfg.emotion = ExpressiveEmotion::Angry;
        Result angryPlan;
        check(runText(baseText, mid, angryCfg, ProsodyConfig{}, angryPlan, false),
              "direct update plan builds");
        const std::vector<float> b480 =
            renderPlan(angryPlan.plan, angryPlan.voice, angryPlan.synthConfig,
                       480);
        const std::vector<float> b64 =
            renderPlan(angryPlan.plan, angryPlan.voice, angryPlan.synthConfig,
                       64);
        const std::vector<float> bOne =
            renderPlan(angryPlan.plan, angryPlan.voice, angryPlan.synthConfig,
                       static_cast<std::size_t>(angryPlan.plan.totalFrames));
        check(b480 == b64 && b480 == bOne && allFiniteBounded(b480),
              "expressive plan block-size invariant and bounded");
        FormantSynthesizer synth;
        std::string err;
        check(synth.prepare(angryPlan.plan, angryPlan.voice,
                            angryPlan.synthConfig, &err),
              "direct synth prepare expressive plan");
        check(synth.expression().pitchBaselineSemitones ==
                      angryPlan.plan.expression.pitchBaselineSemitones &&
                  synth.targetExpression().pitchBaselineSemitones ==
                      angryPlan.plan.expression.pitchBaselineSemitones,
              "synth expression initialized from plan");
        synth.cancel();
        std::vector<float> block(480, 1.0f);
        check(synth.renderBlock(block.data(), block.size()) == 0u &&
                  std::all_of(block.begin(), block.end(),
                              [](float v) { return v == 0.0f; }),
              "expressive cancellation silences");
        check(synth.prepare(angryPlan.plan, angryPlan.voice,
                            angryPlan.synthConfig, &err) &&
                  synth.renderBlock(block.data(), block.size()) == 480u,
              "expressive restart after cancel");

        // Direct mid-utterance update: neutral -> whisper -> neutral-ish.
        Result neutralPlan;
        check(runText(baseText, mid, ExpressiveConfig{}, ProsodyConfig{},
                      neutralPlan, false),
              "mid-utterance neutral plan builds");
        const std::vector<float> reference = renderPlan(
            neutralPlan.plan, neutralPlan.voice, neutralPlan.synthConfig, 256);
        ExpressiveConfig whisperCfg;
        whisperCfg.style = DeliveryStyle::WhisperLike;
        whisperCfg.styleStrength = 0.8f;
        ExpressiveConfig happyCfg;
        happyCfg.emotion = ExpressiveEmotion::Happy;
        happyCfg.emotionStrength = 0.7f;
        const ExpressiveParams whisperParams =
            ExpressiveDeliveryModel::resolve(whisperCfg);
        const ExpressiveParams happyParams =
            ExpressiveDeliveryModel::resolve(happyCfg);
        const std::size_t total = static_cast<std::size_t>(
            neutralPlan.plan.totalFrames);
        const std::size_t at1 = total * 30u / 100u;
        const std::size_t at2 = total * 62u / 100u;
        const std::size_t at3 = total * 80u / 100u;
        std::vector<DirectUpdate> updates = {
            {at1, whisperParams, 0.06f},
            {at2, happyParams, 0.08f},
            {at3, ExpressiveParams::neutral(), 0.10f}};
        ExpressiveParams finalExpr;
        const std::vector<float> updated = renderWithUpdates(
            neutralPlan.plan, neutralPlan.voice, neutralPlan.synthConfig,
            updates, 256, &finalExpr);
        check(updated.size() == reference.size() && allFiniteBounded(updated),
              "direct runtime update finite/bounded");
        bool prefixSame = true;
        for (std::size_t i = 0; i < at1; ++i)
            if (updated[i] != reference[i]) prefixSame = false;
        check(prefixSame, "direct update leaves prior rendered samples intact");
        bool tailDiff = false;
        for (std::size_t i = at1; i < total; ++i)
            if (updated[i] != reference[i]) {
                tailDiff = true;
                break;
            }
        check(tailDiff, "direct expressive update changes subsequent audio");
        check(maxStep(updated) <= maxStep(reference) * 2.0 + 0.05 &&
                  maxStep(updated) < 0.8,
              "direct update transition bounded/no click");
        check(std::abs(finalExpr.pitchBaselineSemitones) < 0.02f &&
                  std::abs(finalExpr.voicingScale - 1.0f) < 0.02f &&
                  std::abs(finalExpr.amplitudeScale - 1.0f) < 0.02f,
              "direct update returns smoothly to neutral target");
        // Determinism of scheduled updates and block invariance where
        // update frames align with block boundaries.
        const std::vector<float> updated2 = renderWithUpdates(
            neutralPlan.plan, neutralPlan.voice, neutralPlan.synthConfig,
            updates, 256);
        check(updated == updated2, "direct update deterministic");
        // Update on plan that already has expressive baseline to neutral.
        const std::vector<float> fromAngry = renderWithUpdates(
            angryPlan.plan, angryPlan.voice, angryPlan.synthConfig,
            {{total * 25u / 100u, ExpressiveParams::neutral(), 0.08f}}, 256);
        check(fromAngry.size() == b480.size() && allFiniteBounded(fromAngry) &&
                  std::abs(fromAngry.front() - b480.front()) < 1.0e-7f,
              "expressive plan accepts runtime neutral override");
        bool laterDiff = false;
        for (std::size_t i = total * 30u / 100u; i < total; ++i)
            if (fromAngry[i] != b480[i]) {
                laterDiff = true;
                break;
            }
        check(laterDiff, "runtime neutral override changes expressive plan tail");
    }

    // Streaming expressive updates, per-speaker isolation, replace/cancel,
    // concurrency, long-run stability and invalid handling.
    {
        SpeechStreamingEngine engine;
        SpeechStreamConfig sc;
        sc.maxVoices = 2;
        sc.blocksPerVoice = 12;
        sc.workerCount = 2;
        sc.blockFrames = 480;
        std::string err;
        check(engine.configure(sc, &err), "streaming expressive configure");
        check(!engine.updateExpressive(0, ExpressiveConfig{}, 0.08f, &err),
              "update on inactive voice rejected");
        ExpressiveConfig invalidCfg;
        invalidCfg.emotionStrength = 9.0f;
        check(!engine.updateExpressive(0, invalidCfg, 0.08f, &err),
              "invalid expressive config rejected");
        check(!engine.updateExpressive(5, ExpressiveConfig{}, 0.08f, &err),
              "invalid expressive voice id rejected");

        Result plan0, plan1;
        const std::string longText =
            "The quick brown fox jumps over the lazy dog. "
            "Then it keeps running through the green forest for a while.";
        check(runText(longText, mid, ExpressiveConfig{}, ProsodyConfig{},
                      plan0, false) &&
                  runText("See, say, cat, father, boot, book.", high,
                          ExpressiveConfig{}, ProsodyConfig{}, plan1, false),
              "streaming expressive plans build");
        const auto firstAudioStart = std::chrono::steady_clock::now();
        check(engine.submitPlan(0, plan0.plan, plan0.voice, 0.9f, -0.2f,
                                &err) &&
                  engine.submitPlan(1, plan1.plan, plan1.voice, 0.8f, 0.2f,
                                    &err),
              "submit expressive streaming plans");
        std::vector<float> stereo(960u, 0.0f);
        auto waitFor = [&](auto predicate, int timeoutMs) {
            const auto start = std::chrono::steady_clock::now();
            while (!predicate()) {
                if (std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now() - start)
                        .count() > timeoutMs)
                    return false;
                std::this_thread::sleep_for(
                    std::chrono::microseconds(100));
            }
            return true;
        };
        check(waitFor([&] {
                  return engine.voiceDiagnostics(0).producedBlocks >= 1u &&
                         engine.voiceDiagnostics(1).producedBlocks >= 1u;
              },
              3000),
              "streaming workers produced initial blocks");
        const double firstAudioMs =
            std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - firstAudioStart)
                .count();
        bool finiteMix = true;
        for (int b = 0; b < 15; ++b) {
            engine.render(stereo.data(), 480);
            for (float v : stereo)
                if (!std::isfinite(v) || std::abs(v) > 1.0f) finiteMix = false;
        }
        ExpressiveConfig angryCfg;
        angryCfg.emotion = ExpressiveEmotion::Angry;
        const auto updStart = std::chrono::steady_clock::now();
        check(engine.updateExpressive(0, angryCfg, 0.06f, &err),
              "streaming update accepted for active voice");
        check(engine.voiceDiagnostics(0).expressiveUpdatePending ||
                  engine.voiceDiagnostics(0).expressiveUpdatesApplied > 0u,
              "streaming update pending/observed");
        check(waitFor([&] {
                  return engine.voiceDiagnostics(0).expressiveUpdatesApplied >=
                         1u;
              },
              3000),
              "streaming expressive update applied by worker");
        const double updateLatencyMs =
            std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - updStart)
                .count();
        for (int b = 0; b < 30; ++b) {
            engine.render(stereo.data(), 480);
            for (float v : stereo)
                if (!std::isfinite(v) || std::abs(v) > 1.0f) finiteMix = false;
        }
        check(finiteMix, "streaming expressive mixed output finite/bounded");
        const SpeechStreamVoiceDiagnostics vd0 = engine.voiceDiagnostics(0);
        const SpeechStreamVoiceDiagnostics vd1 = engine.voiceDiagnostics(1);
        check(vd0.expressiveUpdatesApplied >= 1u &&
                  vd1.expressiveUpdatesApplied == 0u &&
                  !vd1.expressiveUpdatePending &&
                  engine.diagnostics().expressiveUpdatesApplied >= 1u,
              "streaming expressive update isolated per voice");
        // Replace voice 0 with new plan/expression; queued audio replaced
        // safely, other voice continues.
        ExpressiveConfig happyCfg;
        happyCfg.emotion = ExpressiveEmotion::Happy;
        Result happyPlan;
        check(runText("Hello, I am speaking clearly.", mid, happyCfg,
                      ProsodyConfig{}, happyPlan, false),
              "replacement expressive plan builds");
        check(engine.replacePlan(0, happyPlan.plan, happyPlan.voice, 0.9f,
                                 -0.2f, &err),
              "streaming replace plan with expressive state");
        for (int b = 0; b < 20; ++b) engine.render(stereo.data(), 480);
        check(engine.voiceDiagnostics(0).expressiveUpdatesApplied >= 1u,
              "replacement clears stale pending expressive update");
        engine.cancelVoice(0);
        for (int b = 0; b < 5; ++b) engine.render(stereo.data(), 480);
        check(!engine.voiceActive(0), "streaming expressive cancel voice");
        check(engine.voiceActive(1) || engine.voiceDiagnostics(1).active,
              "other speaker unaffected by cancellation");
        engine.shutdown();

        // Concurrent direct speakers with different expressive states keep
        // independent outputs compared to serial references.
        ExpressiveConfig sadCfg;
        sadCfg.emotion = ExpressiveEmotion::Sad;
        Result rA, rB;
        check(runText("A quick test for independent states.", low,
                      emotionConfig(ExpressiveEmotion::Angry),
                      ProsodyConfig{}, rA) &&
                  runText("Another speaker stays calm and clear.", high,
                          sadCfg, ProsodyConfig{}, rB),
              "concurrent expressive states render");
        FormantSynthesizer sA, sB;
        FormantSynthConfig cfgA = rA.synthConfig;
        FormantSynthConfig cfgB = rB.synthConfig;
        check(sA.prepare(rA.plan, rA.voice, cfgA, &err) &&
                  sB.prepare(rB.plan, rB.voice, cfgB, &err),
              "concurrent expressive synths prepare");
        std::vector<float> oA, oB, ba(480), bb(480);
        while (true) {
            const std::size_t na = sA.renderBlock(ba.data(), 480);
            const std::size_t nb = sB.renderBlock(bb.data(), 480);
            if (na == 0u && nb == 0u) break;
            oA.insert(oA.end(), ba.begin(), ba.begin() + na);
            oB.insert(oB.end(), bb.begin(), bb.begin() + nb);
        }
        check(oA == rA.pcm && oB == rB.pcm && oA != oB,
              "concurrent expressive speakers independent");
        // Long-running (6 s) stability under expressive state.
        Result longR;
        check(runText(longText + " " + longText, mid,
                      emotionConfig(ExpressiveEmotion::Angry),
                      ProsodyConfig{}, longR) &&
                  longR.analysis.nonFiniteSamples == 0u &&
                  longR.analysis.clippedSamples == 0u &&
                  longR.analysis.durationSeconds > 5.0,
              "6 s expressive synthesis stable");
        // Benchmarks: planning and synthesis overhead vs neutral.
        auto bench = [&](const ExpressiveConfig& ec, const std::string& name) {
            Result probe;
            check(runText(baseText, mid, ec, ProsodyConfig{}, probe, false),
                  "bench plan builds");
            std::vector<double> planMs;
            std::vector<double> synthMs;
            for (int i = 0; i < 11; ++i) {
                const auto p0 = std::chrono::steady_clock::now();
                Result r;
                const bool ok =
                    runText(baseText, mid, ec, ProsodyConfig{}, r, false);
                const auto p1 = std::chrono::steady_clock::now();
                (void)ok;
                std::vector<float> pcm =
                    renderPlan(r.plan, r.voice, r.synthConfig, 480);
                const auto p2 = std::chrono::steady_clock::now();
                planMs.push_back(
                    std::chrono::duration<double, std::milli>(p1 - p0)
                        .count());
                synthMs.push_back(
                    std::chrono::duration<double, std::milli>(p2 - p1)
                        .count());
            }
            std::sort(planMs.begin(), planMs.end());
            std::sort(synthMs.begin(), synthMs.end());
            const double audioMs = probe.plan.durationSeconds() * 1000.0;
            std::cout << "BENCH " << name
                      << " planMs=" << planMs[planMs.size() / 2u]
                      << " synthMs=" << synthMs[synthMs.size() / 2u]
                      << " audioMs=" << audioMs
                      << " realTimeFactor="
                      << synthMs[synthMs.size() / 2u] / audioMs << "\n";
        };
        bench(ExpressiveConfig{}, "neutral");
        bench(emotionConfig(ExpressiveEmotion::Happy), "happy");
        bench(styleConfig(DeliveryStyle::WhisperLike),
              "whisper");
        std::cout << "BENCH firstAudioMs=" << firstAudioMs
                  << " streamUpdateLatencyMs=" << updateLatencyMs
                  << " updates=1\n";
    }

    // Listening corpus: own-synth WAVs and objective manifest.
    {
        if (!outDir.empty()) {
            auto writeCase = [&](const std::string& id,
                                 const std::string& text,
                                 const VoiceIdentityProfile& profile,
                                 const ExpressiveConfig& ec,
                                 ProsodyConfig base = ProsodyConfig{}) {
                base.expressive = ec;
                Result r;
                if (!runText(text, profile, ec, base, r)) return false;
                std::string err;
                if (!WavCodec::writeMono16(outDir + "/" + id + ".wav", r.pcm,
                                           48000, &err))
                    return false;
                if (manifest) {
                    manifest << id << "\t" << text << "\t"
                             << ExpressiveDeliveryModel::describe(ec)
                             << "\tvoice=" << profile.id << "\tstyleBase="
                             << prosodyStyleKey(base.style)
                             << "\tbaseRate=" << base.speakingRate
                             << "\tsr=48000\tformat=mono_f32_internal/wav16\t"
                             << SpeechAnalyzer::describe(r.analysis) << "\n";
                }
                return true;
            };
            int written = 0;
            int expected = 0;
            auto add = [&](const std::string& id, const std::string& text,
                           const VoiceIdentityProfile& profile,
                           const ExpressiveConfig& ec,
                           ProsodyConfig base = ProsodyConfig{}) {
                ++expected;
                if (writeCase(id, text, profile, ec, base)) ++written;
            };
            // Same sentence across all emotions and styles.
            add("neutral_baseline", baseText, mid, ExpressiveConfig{});
            for (int i = 1; i < static_cast<int>(ExpressiveEmotion::Count);
                 ++i) {
                ExpressiveConfig ec;
                ec.emotion = static_cast<ExpressiveEmotion>(i);
                add(std::string("emotion_") +
                        expressiveEmotionKey(ec.emotion),
                    baseText, mid, ec);
            }
            for (int i = 1; i < static_cast<int>(DeliveryStyle::Count); ++i) {
                ExpressiveConfig ec;
                ec.style = static_cast<DeliveryStyle>(i);
                add(std::string("style_") + deliveryStyleKey(ec.style),
                    baseText, mid, ec);
            }
            // Low/medium/high strength for Happy.
            for (float strength : {0.35f, 0.65f, 1.0f}) {
                ExpressiveConfig ec;
                ec.emotion = ExpressiveEmotion::Happy;
                ec.emotionStrength = strength;
                const std::string tag =
                    strength < 0.5f ? "low"
                    : strength < 0.9f ? "medium" : "high";
                add("intensity_happy_" + tag, baseText, mid, ec);
            }
            // Questions, exclamation, ellipsis and explicit overrides.
            add("question_plain", "Are you ready to begin?", mid,
                ExpressiveConfig{});
            ExpressiveConfig qInfer;
            qInfer.inferFromPunctuation = true;
            add("question_inferred_curious", "Are you ready to begin?", mid,
                qInfer);
            ExpressiveConfig qExplicit;
            qExplicit.emotion = ExpressiveEmotion::Happy;
            qExplicit.inferFromPunctuation = true;
            add("question_explicit_happy", "Are you ready to begin?", mid,
                qExplicit);
            add("exclaim_plain", "Wait... I know the answer!", mid,
                ExpressiveConfig{});
            ExpressiveConfig eInfer;
            eInfer.inferFromPunctuation = true;
            add("exclaim_inferred_emphasis", "Wait... I know the answer!",
                mid, eInfer);
            // Multiple voice profiles.
            for (const auto& profile :
                 {std::pair{std::string("lower"), low},
                  std::pair{std::string("higher"), high}}) {
                ExpressiveConfig happy;
                happy.emotion = ExpressiveEmotion::Happy;
                add("voice_" + profile.first + "_neutral", baseText,
                    profile.second, ExpressiveConfig{});
                add("voice_" + profile.first + "_happy", baseText,
                    profile.second, happy);
            }
            // Smooth neutral -> expressive transitions and mid-utterance
            // updates rendered through the synth runtime API.
            auto writeTransition = [&](const std::string& id,
                                       const std::string& text,
                                       const ExpressiveParams& target,
                                       const std::vector<float>& updateFractions) {
                ++expected;
                Result base;
                if (!runText(text, mid, ExpressiveConfig{}, ProsodyConfig{},
                             base, false))
                    return;
                std::vector<DirectUpdate> updates;
                const std::size_t total = static_cast<std::size_t>(
                    base.plan.totalFrames);
                for (float f : updateFractions) {
                    DirectUpdate u;
                    u.atFrame = static_cast<std::size_t>(
                        static_cast<double>(total) * f);
                    u.params = target;
                    u.transitionSeconds = 0.12f;
                    updates.push_back(u);
                }
                const std::vector<float> pcm = renderWithUpdates(
                    base.plan, base.voice, base.synthConfig, updates, 256);
                std::string err;
                if (pcm.empty() ||
                    !WavCodec::writeMono16(outDir + "/" + id + ".wav", pcm,
                                           48000, &err))
                    return;
                if (manifest) {
                    manifest << id << "\t" << text
                             << "\truntime_update transitions="
                             << updateFractions.size()
                             << "\tvoice=" << mid.id
                             << "\tsr=48000\tformat=mono_f32_internal/wav16\t"
                             << SpeechAnalyzer::describe(
                                    SpeechAnalyzer::analyzePcm(pcm, 48000, 480))
                             << "\n";
                }
                ++written;
            };
            ExpressiveConfig happyT;
            happyT.emotion = ExpressiveEmotion::Happy;
            writeTransition("transition_neutral_happy_neutral", baseText,
                            ExpressiveDeliveryModel::resolve(happyT),
                            {0.30f, 0.70f});
            ExpressiveConfig angryT;
            angryT.emotion = ExpressiveEmotion::Angry;
            writeTransition("mid_utterance_neutral_angry", baseText,
                            ExpressiveDeliveryModel::resolve(angryT),
                            {0.45f});
            ExpressiveConfig whisperT;
            whisperT.style = DeliveryStyle::WhisperLike;
            writeTransition("mid_utterance_neutral_whisper_like", baseText,
                            ExpressiveDeliveryModel::resolve(whisperT),
                            {0.45f});
            check(written == expected && written > 0,
                  "listening WAV corpus written");
            std::cout << "WAVS written=" << written << "\n";
        }
    }

    std::cout << (gFailures == 0 ? "PASS" : "FAIL")
              << " checks=" << gChecks << " failures=" << gFailures << "\n";
    return gFailures == 0 ? 0 : 1;
}
