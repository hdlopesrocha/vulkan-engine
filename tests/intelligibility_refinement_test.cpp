// CPU-only intelligibility refinement regression/diagnostics/benchmark test.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "src/core/voice/WavCodec.hpp"
#include "src/core/voice/coarticulation/CoarticulationModel.hpp"
#include "src/core/voice/diagnostics/SpeechAnalyzer.hpp"
#include "src/core/voice/formant/EnglishFormantTable.hpp"
#include "src/core/voice/formant/FormantSynthesizer.hpp"
#include "src/core/voice/identity/VoiceIdentityPresets.hpp"
#include "src/core/voice/phoneme/EnglishPhonemeEngine.hpp"
#include "src/core/voice/phoneme/EnglishPhonemeTraits.hpp"
#include "src/core/voice/prosody/ProsodyEngine.hpp"
#include "src/core/voice/streaming/SpeechStreamingEngine.hpp"
#include "src/core/voice/tract/VocalTractModel.hpp"

namespace {
int gChecks = 0;
int gFailures = 0;
void check(bool condition, const std::string& message) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        if (gFailures <= 120) std::cout << "FAIL: " << message << "\n";
    }
}

std::string wordKeys(const EnglishPronunciationPlan& plan,
                     const std::string& word) {
    for (const EnglishWordPronunciation& w : plan.words) {
        if (w.word != word) continue;
        std::string out;
        for (std::size_t i = 0; i < w.phonemes.size(); ++i) {
            if (i) out.push_back(' ');
            out += englishPhonemeKey(w.phonemes[i]);
            out += static_cast<char>('0' + phonemeStressToDigit(w.stress[i]));
        }
        return out;
    }
    return {};
}

struct PipelineResult {
    EnglishPronunciationPlan phonemes;
    ProsodyPlan prosody;
    FormantSynthesisPlan plan;
    std::vector<float> pcm;
    FormantVoice voice;
    FormantSynthConfig synthConfig;
};

bool runText(const std::string& text, const VoiceIdentityProfile& profile,
             const ProsodyConfig& prosodyCfg, PipelineResult& out,
             bool renderAudio = true) {
    std::string err;
    if (!EnglishPhonemeEngine::analyze(text, out.phonemes, &err)) return false;
    out.voice = profile.toFormantVoice();
    if (!ProsodyEngine::build(out.phonemes, out.voice, prosodyCfg,
                              out.prosody, &err))
        return false;
    if (!ProsodyEngine::applyToFormantPlan(out.prosody, out.phonemes, out.voice,
                                           out.synthConfig, out.plan, &err))
        return false;
    if (!renderAudio) return true;
    FormantSynthesizer synth;
    if (!synth.prepare(out.plan, out.voice, out.synthConfig, &err)) return false;
    out.pcm.reserve(static_cast<std::size_t>(out.plan.totalFrames));
    std::vector<float> block(480u, 0.0f);
    while (true) {
        const std::size_t n = synth.renderBlock(block.data(), block.size());
        if (n == 0u) break;
        out.pcm.insert(out.pcm.end(), block.begin(), block.begin() + n);
    }
    return out.pcm.size() == out.plan.totalFrames;
}

FormantSynthesisPlan syntheticPlan(const std::vector<EnglishPhoneme>& phones,
                                   double secondsEach) {
    FormantSynthesisPlan plan;
    plan.sampleRate = 48000;
    plan.seed = 91u;
    uint64_t cursor = 0;
    for (EnglishPhoneme ph : phones) {
        FormantSegment seg;
        seg.symbolId = static_cast<uint16_t>(ph);
        seg.startFrame = cursor;
        seg.frameCount = static_cast<uint32_t>(
            std::max<double>(1.0, std::llround(secondsEach * 48000.0)));
        seg.target = EnglishFormantTable::params(ph);
        seg.amplitude = 1.0f;
        if (englishPhonemeIsVowel(ph)) seg.stress = 1.0f;
        plan.segments.push_back(seg);
        cursor += seg.frameCount;
    }
    plan.totalFrames = cursor;
    VocalTractModel::apply(plan);
    CoarticulationModel::apply(plan);
    return plan;
}

std::vector<float> renderPlan(const FormantSynthesisPlan& plan,
                              FormantVoice voice = FormantVoice::neutral(),
                              std::size_t blockSize = 480) {
    FormantSynthesizer synth;
    FormantSynthConfig cfg;
    cfg.sampleRate = plan.sampleRate;
    std::string err;
    if (!synth.prepare(plan, voice, cfg, &err)) return {};
    std::vector<float> out;
    out.reserve(static_cast<std::size_t>(plan.totalFrames));
    std::vector<float> b(blockSize, 0.0f);
    while (true) {
        const std::size_t n = synth.renderBlock(b.data(), blockSize);
        if (n == 0u) break;
        out.insert(out.end(), b.begin(), b.begin() + n);
    }
    return out;
}

double rmsRange(const std::vector<float>& x, std::size_t begin,
                std::size_t count) {
    const std::size_t end = std::min(x.size(), begin + count);
    if (begin >= end) return 0.0;
    double s = 0.0;
    for (std::size_t i = begin; i < end; ++i)
        s += static_cast<double>(x[i]) * x[i];
    return std::sqrt(s / static_cast<double>(end - begin));
}

// Spectrum over high band for short isolated segments.
double bandHighRatio(const std::vector<float>& pcm, std::size_t begin,
                     std::size_t count) {
    if (count < 64u || begin + count > pcm.size()) return 0.0;
    double low = 0.0, high = 0.0;
    for (int k = 1; k <= 60; ++k) {
        const double f = 100.0 * k;
        const double w = 2.0 * 3.14159265358979323846 * f / 48000.0;
        double re = 0.0, im = 0.0;
        for (std::size_t n = 0; n < count; ++n) {
            const double win = 0.5 - 0.5 * std::cos(
                2.0 * 3.14159265358979323846 * static_cast<double>(n) /
                static_cast<double>(count - 1u));
            const double v = pcm[begin + n] * win;
            re += v * std::cos(w * static_cast<double>(n));
            im -= v * std::sin(w * static_cast<double>(n));
        }
        const double p = re * re + im * im;
        if (f <= 700.0) low += p;
        else if (f >= 2500.0) high += p;
    }
    return high / std::max(1e-12, low + high);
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
    if (!outDir.empty())
        manifest.open(outDir + "/manifest.tsv");

    const VoiceIdentityProfile mid = VoiceIdentityPresets::midRange();

    // Pronunciation correctness fixes (phoneme generation, separate from DSP).
    {
        EnglishPronunciationPlan plan;
        std::string err;
        check(EnglishPhonemeEngine::analyze(
                  "ready doing over lazy going want another listen "
                  "remember together tomorrow answer quiet quite.",
                  plan, &err),
              "expanded exception lexicon analyzed");
        check(wordKeys(plan, "ready") == "R0 EH1 D0 IY0", "ready /rɛdi/");
        check(wordKeys(plan, "doing") == "D0 UW1 IH0 NG0", "doing");
        check(wordKeys(plan, "over") == "OW1 V0 ER0", "over");
        check(wordKeys(plan, "lazy") == "L0 EY1 Z0 IY0", "lazy");
        check(wordKeys(plan, "going") == "G0 OW1 IH0 NG0", "going");
        check(wordKeys(plan, "want") == "W0 AA1 N0 T0", "want");
        check(wordKeys(plan, "another") == "AH0 N0 AH1 DH0 ER0",
              "another");
        check(wordKeys(plan, "listen") == "L0 IH1 S0 AH0 N0", "listen");
        check(wordKeys(plan, "answer") == "AE1 N0 S0 ER0", "answer");
        check(wordKeys(plan, "quiet") == "K0 W0 AY1 AH0 T0", "quiet");
        check(plan.phonemes.size() > 50u && plan.words.size() == 14u,
              "phoneme sequence length and word segmentation preserved");
        bool stressPresent = false;
        for (PhonemeStress s : plan.stress)
            if (s == PhonemeStress::Primary) stressPresent = true;
        check(stressPresent, "lexical stress preserved");
    }

    // Vowel acoustic distinction/stability, diphthong trajectories, stress
    // duration/reduction.
    {
        const EnglishPhoneme vowels[] = {
            EnglishPhoneme::IY, EnglishPhoneme::IH, EnglishPhoneme::EY,
            EnglishPhoneme::EH, EnglishPhoneme::AE, EnglishPhoneme::AA,
            EnglishPhoneme::AO, EnglishPhoneme::OW, EnglishPhoneme::UH,
            EnglishPhoneme::UW, EnglishPhoneme::AH, EnglishPhoneme::ER,
            EnglishPhoneme::AY, EnglishPhoneme::AW, EnglishPhoneme::OY};
        std::vector<double> centroids;
        for (EnglishPhoneme v : vowels) {
            const FormantSynthesisPlan plan = syntheticPlan({v}, 0.45);
            const std::vector<float> pcm = renderPlan(plan);
            const SpeechAnalysis a = SpeechAnalyzer::analyzePcm(pcm, 48000, 480);
            centroids.push_back(a.spectralCentroidHz);
            check(!pcm.empty() && a.nonFiniteSamples == 0u &&
                      a.clippedSamples == 0u && a.peak <= 1.0 &&
                      a.rms > 0.0005 && a.spectralCentroidHz > 0.0,
                  "vowel renders stable and bounded");
        }
        check(centroids[0] != centroids[5] && centroids[9] != centroids[0],
              "vowel spectral centroids distinct");
        // Diphthong plan has start/end targets and audible trajectory.
        for (EnglishPhoneme d : {EnglishPhoneme::AY, EnglishPhoneme::OW,
                                 EnglishPhoneme::AW, EnglishPhoneme::OY,
                                 EnglishPhoneme::EY}) {
            const FormantSynthesisPlan plan = syntheticPlan({d}, 0.35);
            check(plan.segments[0].target.f1End > 0.0f &&
                      plan.segments[0].target.f2End > 0.0f &&
                      (std::abs(plan.segments[0].target.f2End -
                                plan.segments[0].target.f2) > 100.0f ||
                       std::abs(plan.segments[0].target.f1End -
                                plan.segments[0].target.f1) > 80.0f),
                  "diphthong has distinct two-target formant trajectory");
            const std::vector<float> pcm = renderPlan(plan);
            const SpeechAnalysis early = SpeechAnalyzer::analyzePcm(
                std::vector<float>(pcm.begin(), pcm.begin() + pcm.size() / 3u),
                48000);
            const SpeechAnalysis late = SpeechAnalyzer::analyzePcm(
                std::vector<float>(pcm.end() - pcm.size() / 3u, pcm.end()),
                48000);
            check(std::abs(early.spectralCentroidHz - late.spectralCentroidHz) >
                      5.0,
                  "diphthong spectral centroid moves over time");
        }
        // Stress-dependent duration/amplitude and phrase-final lengthening via
        // actual prosody plan for a multisyllabic word.
        PipelineResult banana;
        check(runText("banana", mid, ProsodyConfig{}, banana, false),
              "banana pipeline");
        double primaryDur = 0.0, secondaryDur = 0.0, unstressedDur = 0.0;
        double primaryAmp = 0.0, unstressedAmp = 1e9;
        for (const ProsodyPhoneme& p : banana.prosody.phonemes) {
            if (!englishPhonemeIsVowel(
                    static_cast<EnglishPhoneme>(p.symbolId))) continue;
            if (p.stress == PhonemeStress::Primary) {
                primaryDur = p.durationSeconds; primaryAmp = p.amplitude;
            } else if (p.stress == PhonemeStress::Secondary) {
                secondaryDur = p.durationSeconds;
            } else {
                unstressedDur = std::max(unstressedDur, p.durationSeconds);
                unstressedAmp = std::min<double>(unstressedAmp, p.amplitude);
            }
        }
        check(primaryDur > unstressedDur * 1.1 &&
                  primaryAmp > unstressedAmp * 1.15 &&
                  primaryDur > secondaryDur,
              "primary stress longer/louder than unstressed/secondary");
        PipelineResult edu;
        check(runText("education", mid, ProsodyConfig{}, edu, false),
              "education pipeline");
        bool sawSecondary = false, sawPrimary = false;
        for (const ProsodyPhoneme& p : edu.prosody.phonemes) {
            if (p.stress == PhonemeStress::Secondary) sawSecondary = true;
            if (p.stress == PhonemeStress::Primary) sawPrimary = true;
        }
        check(sawPrimary && sawSecondary,
              "primary and secondary lexical stress represented");
        // Function word reduction vs content vowel.
        PipelineResult fn;
        check(runText("the cat", mid, ProsodyConfig{}, fn, false),
              "function word pipeline");
        double theDur = 0.0, catDur = 0.0;
        for (const ProsodyPhoneme& p : fn.prosody.phonemes) {
            if (p.phonemeIndex == 1u) theDur = p.durationSeconds;
            if (p.phonemeIndex == 3u) catDur = p.durationSeconds;
        }
        check(theDur > 0.0 && catDur > theDur * 1.15,
              "function word shortened relative to content vowel");
        // Pipeline sentence with new words renders finite.
        PipelineResult readyQ;
        check(runText("Are you ready?", mid, ProsodyConfig{}, readyQ),
              "ready question renders");
        const SpeechAnalysis rq =
            SpeechAnalyzer::analyzePcm(readyQ.pcm, 48000, 480);
        check(rq.nonFiniteSamples == 0u && rq.clippedSamples == 0u &&
                  rq.rms > 0.001 && rq.f0MedianHz > 100.0,
              "question speech audio metrics sane");
    }

    // Consonant refinement: stop closure/aspiration, place noise shaping,
    // fricative spectra, affricate/nasal/approximant contrasts.
    {
        // Voiceless stops now carry post-burst aspiration; voiced stops do not.
        auto stopTailMetrics = [](EnglishPhoneme stop,
                                  const std::vector<float>& pcm,
                                  std::size_t stopFrames,
                                  double& tailRms, double& tailHighRatio,
                                  double& closureRms) {
            closureRms = rmsRange(pcm, 0, stopFrames / 3u);
            const std::size_t tailBegin =
                stopFrames / 2u + stopFrames / 4u;
            const std::size_t tailCount = stopFrames - tailBegin;
            tailRms = rmsRange(pcm, tailBegin, tailCount);
            tailHighRatio = bandHighRatio(pcm, tailBegin, tailCount);
            (void)stop;
        };
        FormantSynthesisPlan pPlan = syntheticPlan({EnglishPhoneme::P}, 0.12);
        FormantSynthesisPlan bPlan = syntheticPlan({EnglishPhoneme::B}, 0.12);
        const std::vector<float> pPcm = renderPlan(pPlan);
        const std::vector<float> bPcm = renderPlan(bPlan);
        const std::size_t stopFrames = pPlan.segments[0].frameCount;
        double pTailRms, pHigh, pClosure;
        double bTailRms, bHigh, bClosure;
        stopTailMetrics(EnglishPhoneme::P, pPcm, stopFrames, pTailRms,
                        pHigh, pClosure);
        stopTailMetrics(EnglishPhoneme::B, bPcm, stopFrames, bTailRms,
                        bHigh, bClosure);
        check(pClosure < pTailRms && bClosure < bTailRms &&
                  pTailRms > 0.0005,
              "stop closure quieter than release/aspiration tail");
        check(pHigh > bHigh && pTailRms > 0.0,
              "voiceless stop tail brighter than voiced stop tail");
        // Fricative spectral ordering after two-resonator noise refinement.
        std::vector<double> highRatios, centroids;
        for (EnglishPhoneme f : {EnglishPhoneme::F, EnglishPhoneme::SH,
                                 EnglishPhoneme::S}) {
            FormantSynthesisPlan plan = syntheticPlan({f}, 0.25);
            const std::vector<float> pcm = renderPlan(plan);
            const SpeechAnalysis a =
                SpeechAnalyzer::analyzePcm(pcm, 48000, 480);
            highRatios.push_back(a.highBandRatio);
            centroids.push_back(a.spectralCentroidHz);
            check(a.nonFiniteSamples == 0u && a.clippedSamples == 0u &&
                      a.peak <= 1.0 && a.rms > 0.0005,
                  "fricative finite bounded audible");
        }
        check(centroids[0] < centroids[1] && centroids[1] < centroids[2],
              "fricative centroids F < SH < S");
        check(highRatios[0] < highRatios[2] &&
                  highRatios[1] < highRatios[2],
              "sibilant S high-band energy above F/SH");
        // Affricate closure-to-frication energy progression.
        FormantSynthesisPlan chPlan =
            syntheticPlan({EnglishPhoneme::CH}, 0.15);
        const std::vector<float> chPcm = renderPlan(chPlan);
        const std::size_t chFrames = chPlan.segments[0].frameCount;
        check(rmsRange(chPcm, 0, chFrames / 5u) <
                  rmsRange(chPcm, chFrames * 3u / 5u, chFrames / 3u),
              "affricate closure quieter than release tail");
        // Nasal low-frequency enhancement.
        FormantSynthesisPlan nasalPlain =
            syntheticPlan({EnglishPhoneme::AA}, 0.35);
        FormantSynthesisPlan nasalOn = nasalPlain;
        nasalOn.segments[0].target.nasal = 0.85f;
        const SpeechAnalysis np = SpeechAnalyzer::analyzePcm(
            renderPlan(nasalPlain), 48000);
        const SpeechAnalysis no = SpeechAnalyzer::analyzePcm(
            renderPlan(nasalOn), 48000);
        check(no.lowBandRatio > np.lowBandRatio,
              "nasal coupling increases low-band ratio");
        // Stop place burst center differentiation from tract mapping.
        auto burstCentroid = [](EnglishPhoneme stop) {
            FormantSynthesisPlan p =
                syntheticPlan({stop}, 0.12);
            const std::vector<float> pcm = renderPlan(p);
            const std::size_t n = p.segments[0].frameCount;
            const std::vector<float> tail(
                pcm.begin() + static_cast<std::ptrdiff_t>(n / 2u),
                pcm.begin() + static_cast<std::ptrdiff_t>(n));
            return SpeechAnalyzer::analyzePcm(tail, 48000).spectralCentroidHz;
        };
        const double cP = burstCentroid(EnglishPhoneme::P);
        const double cT = burstCentroid(EnglishPhoneme::T);
        const double cK = burstCentroid(EnglishPhoneme::K);
        check(cT > cP && cK > cP,
              "alveolar/velar stop release brighter than bilabial");
    }

    // Regression corpus through full pipeline: pronunciations, stress, prosody,
    // questions, pauses, word boundaries, coarticulation, rates, voices.
    {
        struct Item {
            const char* id;
            const char* text;
            VoiceIdentityProfile profile;
            ProsodyConfig prosody;
        };
        std::vector<Item> corpus;
        corpus.push_back({"words", "The quick brown fox jumps over the lazy dog.",
                          mid, ProsodyConfig{}});
        corpus.push_back({"multisyllabic",
                          "Information education together tomorrow.",
                          mid, ProsodyConfig{}});
        corpus.push_back({"vowels", "See, say, cat, father, boot, book.",
                          mid, ProsodyConfig{}});
        corpus.push_back({"clusters",
                          "First, we listen carefully. Then we speak clearly.",
                          mid, ProsodyConfig{}});
        ProsodyConfig q;
        q.style = ProsodyStyle::Question;
        corpus.push_back({"question_ready", "Are you ready?", mid, q});
        corpus.push_back({"question_doing", "What are you doing?", mid,
                          ProsodyConfig{}});
        ProsodyConfig emph;
        emph.style = ProsodyStyle::Emphatic;
        corpus.push_back({"emphatic", "This is very important!", mid, emph});
        ProsodyConfig calm;
        calm.style = ProsodyStyle::Calm;
        corpus.push_back({"calm", "Hello, I am speaking clearly.", mid, calm});
        ProsodyConfig fast;
        fast.speakingRate = 1.5f;
        corpus.push_back({"fast", "The quick brown fox jumps over the lazy dog.",
                          mid, fast});
        ProsodyConfig slow;
        slow.speakingRate = 0.75f;
        corpus.push_back({"slow", "The quick brown fox jumps over the lazy dog.",
                          mid, slow});
        corpus.push_back({"higher_voice",
                          "The quick brown fox jumps over the lazy dog.",
                          VoiceIdentityPresets::higherPitched(),
                          ProsodyConfig{}});
        corpus.push_back({"lower_voice",
                          "The quick brown fox jumps over the lazy dog.",
                          VoiceIdentityPresets::lowerPitched(),
                          ProsodyConfig{}});

        std::vector<double> synthMs;
        for (const Item& item : corpus) {
            PipelineResult r;
            const auto t0 = std::chrono::steady_clock::now();
            const bool ok = runText(item.text, item.profile, item.prosody, r);
            const auto t1 = std::chrono::steady_clock::now();
            check(ok, std::string(item.id) + ": pipeline renders");
            if (!ok) continue;
            synthMs.push_back(
                std::chrono::duration<double, std::milli>(t1 - t0).count());
            const SpeechAnalysis a =
                SpeechAnalyzer::analyzePcm(r.pcm, 48000, 480);
            const SpeechAnalysis pa = SpeechAnalyzer::analyzePlan(r.plan);
            check(a.nonFiniteSamples == 0u && a.clippedSamples == 0u &&
                      a.peak <= 1.0 && a.rms > 0.001 && a.f0MedianHz > 0.0 &&
                      a.spectralCentroidHz > 0.0,
                  std::string(item.id) + ": diagnostics sane");
            check(a.maxBlockBoundaryStep <= a.maxSampleStep + 1.0e-6 &&
                      std::abs(a.lowBandRatio + a.midBandRatio +
                                   a.highBandRatio - 1.0) < 0.02,
                  std::string(item.id) + ": no block seam or band bug");
            check(pa.phonemeCount > 0u && pa.durationSeconds > 0.2 &&
                      pa.voicedSeconds > 0.0 && pa.silenceSeconds > 0.0,
                  std::string(item.id) + ": plan timing/class summary");
            // Determinism and block-size invariance.
            PipelineResult r2;
            check(runText(item.text, item.profile, item.prosody, r2) &&
                      r2.pcm == r.pcm && r2.plan.segments.size() ==
                      r.plan.segments.size(),
                  std::string(item.id) + ": deterministic repeat");
            std::vector<float> b64 = renderPlan(r.plan, r.voice, 64);
            std::vector<float> b480 = renderPlan(r.plan, r.voice, 480);
            check(b64 == r.pcm && b480 == r.pcm,
                  std::string(item.id) + ": block-size invariant");
            // Coarticulation and tract fields present.
            bool hasTractCoart = false;
            for (const FormantSegment& seg : r.plan.segments)
                if (!seg.isSilence && seg.formantTransitionScale > 0.0f)
                    hasTractCoart = true;
            check(hasTractCoart, std::string(item.id) + ": coarticulation applied");
            // Manifest entry + WAV.
            if (!outDir.empty()) {
                std::string wavName = std::string(item.id) + ".wav";
                std::string err;
                WavCodec::writeMono16(outDir + "/" + wavName, r.pcm, 48000,
                                      &err);
                if (manifest) {
                    std::string phones;
                    for (std::size_t i = 0; i < r.phonemes.phonemes.size(); ++i) {
                        if (i) phones.push_back(' ');
                        phones += englishPhonemeKey(r.phonemes.phonemes[i]);
                        phones += static_cast<char>('0' + phonemeStressToDigit(
                            r.phonemes.stress[i]));
                    }
                    manifest << item.id << "\t" << item.text << "\t" << phones
                             << "\tvoice=" << item.profile.id
                             << "\tstyle=" << prosodyStyleKey(item.prosody.style)
                             << "\trate=" << item.prosody.speakingRate
                             << "\tsr=48000\tformat=mono_f32_internal/wav16"
                             << "\t" << SpeechAnalyzer::describe(a) << "\n";
                }
            }
        }
        std::sort(synthMs.begin(), synthMs.end());
        if (!synthMs.empty()) {
            std::cout << "BENCH corpusItems=" << synthMs.size()
                      << " medianTotalPipelineMs="
                      << synthMs[synthMs.size() / 2u] << "\n";
        }

        // Specific prosody distinctions through full pipeline: question types
        // and statement endings, pauses and word boundaries.
        PipelineResult stmt, yesno, wh;
        check(runText("You are ready.", mid, ProsodyConfig{}, stmt, false) &&
                  runText("Are you ready?", mid, ProsodyConfig{}, yesno, false) &&
                  runText("What are you doing?", mid, ProsodyConfig{}, wh, false),
              "contour pipelines build");
        auto lastVoicedVowelPitch = [](const ProsodyPlan& p) {
            float start = 0.0f, end = 0.0f;
            bool found = false;
            for (const ProsodyPhoneme& ph : p.phonemes) {
                if (ph.voiced &&
                    englishPhonemeIsVowel(
                        static_cast<EnglishPhoneme>(ph.symbolId))) {
                    start = ph.pitchStartSemitones;
                    end = ph.pitchEndSemitones;
                    found = true;
                }
            }
            return found ? std::pair<float, float>{start, end}
                         : std::pair<float, float>{0.0f, 0.0f};
        };
        const auto sp = lastVoicedVowelPitch(stmt.prosody);
        const auto yp = lastVoicedVowelPitch(yesno.prosody);
        const auto wp = lastVoicedVowelPitch(wh.prosody);
        check(yp.second > yp.first + 0.5f && sp.second < yp.second,
              "yes/no final rise above statement");
        check(wp.second < wp.first && wp.second < yp.second - 1.5f,
              "wh final fall distinct");
        check(!stmt.prosody.pauses.empty() &&
                  stmt.prosody.pauses.front().durationSeconds > 0.1,
              "sentence pause present");
        // Word boundary coarticulation attenuation already covered; ensure
        // silence/pause pauses have no loud click.
        check(SpeechAnalyzer::analyzePcm(stmt.pcm, 48000, 480).maxSampleStep <
                  0.5,
              "statement has no large discontinuity");

        // Diﬀicult transitions: voiced/unvoiced transition and cluster.
        FormantSynthesisPlan sIY = syntheticPlan(
            {EnglishPhoneme::S, EnglishPhoneme::IY}, 0.12);
        FormantSynthesisPlan zIY = syntheticPlan(
            {EnglishPhoneme::Z, EnglishPhoneme::IY}, 0.12);
        const std::vector<float> sPcm = renderPlan(sIY);
        const std::vector<float> zPcm = renderPlan(zIY);
        const SpeechAnalysis sA = SpeechAnalyzer::analyzePcm(sPcm, 48000, 480);
        const SpeechAnalysis zA = SpeechAnalyzer::analyzePcm(zPcm, 48000, 480);
        check(sPcm != zPcm && zA.lowBandRatio > sA.lowBandRatio &&
                  sA.nonFiniteSamples == 0u && zA.nonFiniteSamples == 0u,
              "voiced/unvoiced transition contrast measurable");
    }

    // Cancellation/restart, independent concurrent speakers, invalid input,
    // long-running stability, streaming integration.
    {
        PipelineResult base;
        check(runText("See, say, cat, father, boot, book.", mid,
                      ProsodyConfig{}, base),
              "regression base renders");
        FormantSynthesizer synth;
        FormantSynthConfig cfg;
        std::string err;
        check(synth.prepare(base.plan, base.voice, cfg, &err),
              "regression synth prepare");
        std::vector<float> block(480);
        synth.renderBlock(block.data(), 480);
        synth.cancel();
        std::fill(block.begin(), block.end(), 1.0f);
        check(synth.renderBlock(block.data(), 480) == 0u &&
                  std::all_of(block.begin(), block.end(),
                              [](float v) { return v == 0.0f; }),
              "cancellation safe");
        check(synth.prepare(base.plan, base.voice, cfg, &err) &&
                  synth.renderBlock(block.data(), 480) == 480u,
              "restart after cancellation");

        // Invalid parameter rejection/sanitization.
        FormantSynthConfig badCfg = cfg;
        badCfg.sampleRate = 1000;
        check(!badCfg.valid(&err), "invalid sample rate rejected");
        FormantVoice invalidVoice;
        invalidVoice.baseF0Hz = 10000.0f;
        invalidVoice.formantScale = 5.0f;
        invalidVoice.sanitize();
        check(std::isfinite(invalidVoice.baseF0Hz) &&
                  invalidVoice.baseF0Hz <= 320.0f &&
                  invalidVoice.formantScale <= 1.35f,
              "voice params sanitized");

        // Concurrent independent speakers.
        PipelineResult a, b;
        check(runText("cat", VoiceIdentityPresets::lowerPitched(),
                      ProsodyConfig{}, a) &&
                  runText("boot", VoiceIdentityPresets::higherPitched(),
                          ProsodyConfig{}, b),
              "concurrent plans render");
        FormantSynthesizer sa, sb;
        check(sa.prepare(a.plan, a.voice, a.synthConfig, &err) &&
                  sb.prepare(b.plan, b.voice, b.synthConfig, &err),
              "concurrent synths prepare");
        std::vector<float> outA, outB, ba(480), bb(480);
        while (true) {
            const std::size_t na = sa.renderBlock(ba.data(), 480);
            const std::size_t nb = sb.renderBlock(bb.data(), 480);
            if (na == 0u && nb == 0u) break;
            outA.insert(outA.end(), ba.begin(), ba.begin() + na);
            outB.insert(outB.end(), bb.begin(), bb.begin() + nb);
        }
        check(outA == a.pcm && outB == b.pcm && outA != outB,
              "concurrent speakers independent");

        // Long-running stability (6 s synthetic vowel+consonant sequence).
        FormantSynthesisPlan longPlan = syntheticPlan(
            {EnglishPhoneme::AA, EnglishPhoneme::S,
             EnglishPhoneme::AA, EnglishPhoneme::IY}, 1.5);
        const std::vector<float> longPcm = renderPlan(longPlan);
        const SpeechAnalysis la =
            SpeechAnalyzer::analyzePcm(longPcm, 48000, 480);
        check(longPcm.size() > 200000u && la.nonFiniteSamples == 0u &&
                  la.clippedSamples == 0u && la.peak <= 1.0,
              "6 s sequence stable/bounded");

        // Streaming engine integration with refined pipeline.
        SpeechStreamingEngine engine;
        SpeechStreamConfig sc;
        sc.maxVoices = 1;
        sc.blocksPerVoice = 8;
        sc.workerCount = 1;
        check(engine.configure(sc, &err), "streaming configure");
        check(engine.submitPlan(0, base.plan, base.voice, 1.0f, 0.0f, &err),
              "streaming submit refined plan");
        const auto start = std::chrono::steady_clock::now();
        while (engine.voiceDiagnostics(0).producedBlocks == 0u &&
               std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now() - start).count() < 3000) {
            std::this_thread::sleep_for(std::chrono::microseconds(100));
        }
        std::vector<float> sb2(960, 0.0f);
        engine.render(sb2.data(), 480);
        bool finiteStream = true;
        for (float v : sb2)
            if (!std::isfinite(v) || std::abs(v) > 1.0f) finiteStream = false;
        check(finiteStream && engine.diagnostics().producedBlocks > 0u,
              "streaming refined output finite");
        engine.shutdown();

        // Diagnostic analysis cost (offline; enabled vs disabled runtime).
        std::vector<double> analyzeMs;
        for (int i = 0; i < 9; ++i) {
            const auto t0 = std::chrono::steady_clock::now();
            const SpeechAnalysis a2 =
                SpeechAnalyzer::analyzePcm(base.pcm, 48000, 480);
            const auto t1 = std::chrono::steady_clock::now();
            (void)a2;
            analyzeMs.push_back(
                std::chrono::duration<double, std::milli>(t1 - t0).count());
        }
        std::sort(analyzeMs.begin(), analyzeMs.end());
        const double medAnalyze = analyzeMs[analyzeMs.size() / 2u];
        const auto t0 = std::chrono::steady_clock::now();
        const std::vector<float> benchPcm = renderPlan(base.plan, base.voice);
        const auto t1 = std::chrono::steady_clock::now();
        const double synthMs =
            std::chrono::duration<double, std::milli>(t1 - t0).count();
        const double audioMs = base.plan.durationSeconds() * 1000.0;
        std::cout << "BENCH refinedAudioMs=" << audioMs
                  << " synthMs=" << synthMs
                  << " realTimeFactor=" << synthMs / audioMs
                  << " offlineAnalyzeMs=" << medAnalyze
                  << " analyzerRuntimeCost=0(not called in RT)\n";
        (void)benchPcm;
    }

    std::cout << (gFailures == 0 ? "PASS" : "FAIL")
              << " checks=" << gChecks << " failures=" << gFailures << "\n";
    return gFailures == 0 ? 0 : 1;
}
