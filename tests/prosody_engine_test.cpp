// CPU-only contract/benchmark test for the real-time prosody engine.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "src/core/voice/WavCodec.hpp"
#include "src/core/voice/formant/FormantSynthesizer.hpp"
#include "src/core/voice/phoneme/EnglishPhonemeEngine.hpp"
#include "src/core/voice/prosody/ProsodyEngine.hpp"

namespace {
int gChecks = 0;
int gFailures = 0;

void check(bool condition, const std::string& message) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        if (gFailures <= 100) std::cout << "FAIL: " << message << "\n";
    }
}

struct Pipeline {
    EnglishPronunciationPlan phonemes;
    ProsodyPlan prosody;
    FormantSynthesisPlan synthesisPlan;
    FormantVoice voice = FormantVoice::neutral();
    FormantSynthConfig synthConfig;
};

bool runPipeline(const std::string& text, const ProsodyConfig& config,
                 Pipeline& out) {
    std::string error;
    if (!EnglishPhonemeEngine::analyze(text, out.phonemes, &error)) {
        std::cout << "analyze error: " << error << "\n";
        return false;
    }
    if (!ProsodyEngine::build(out.phonemes, out.voice, config, out.prosody,
                              &error)) {
        std::cout << "prosody error: " << error << "\n";
        return false;
    }
    if (!ProsodyEngine::applyToFormantPlan(out.prosody, out.phonemes, out.voice,
                                           out.synthConfig, out.synthesisPlan,
                                           &error)) {
        std::cout << "bridge error: " << error << "\n";
        return false;
    }
    return true;
}

std::vector<float> renderPlan(const FormantSynthesisPlan& plan,
                              const FormantVoice& voice,
                              const FormantSynthConfig& config,
                              std::size_t blockSize = 480,
                              std::size_t maxFrames = 0) {
    FormantSynthesizer synth;
    std::string error;
    if (!synth.prepare(plan, voice, config, &error)) return {};
    std::vector<float> out;
    const std::size_t total = maxFrames > 0u
        ? std::min<std::size_t>(maxFrames, plan.totalFrames)
        : static_cast<std::size_t>(plan.totalFrames);
    out.reserve(total);
    std::vector<float> block(blockSize, 0.0f);
    while (out.size() < total) {
        const std::size_t want = std::min(blockSize, total - out.size());
        const std::size_t n = synth.renderBlock(block.data(), want);
        if (n == 0u) break;
        out.insert(out.end(), block.begin(), block.begin() + n);
    }
    return out;
}

struct Stats {
    double peak = 0.0;
    double rms = 0.0;
    bool finite = true;
};

Stats statsOf(const std::vector<float>& pcm) {
    Stats s;
    double sum = 0.0;
    for (float v : pcm) {
        if (!std::isfinite(v)) s.finite = false;
        s.peak = std::max(s.peak, static_cast<double>(std::abs(v)));
        sum += static_cast<double>(v) * v;
    }
    s.rms = std::sqrt(sum / std::max<std::size_t>(1, pcm.size()));
    return s;
}

bool samePcm(const std::vector<float>& a, const std::vector<float>& b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin());
}

int findVowel(const ProsodyPlan& plan, bool stressed, int startFrom = 0) {
    for (int i = startFrom; i < static_cast<int>(plan.phonemes.size()); ++i) {
        const ProsodyPhoneme& p = plan.phonemes[static_cast<std::size_t>(i)];
        if (!englishPhonemeIsVowel(static_cast<EnglishPhoneme>(p.symbolId)))
            continue;
        if (stressed && p.stress == PhonemeStress::Primary) return i;
        if (!stressed && p.stress == PhonemeStress::None) return i;
    }
    return -1;
}

int lastVoicedVowel(const ProsodyPlan& plan) {
    int found = -1;
    for (int i = 0; i < static_cast<int>(plan.phonemes.size()); ++i) {
        const ProsodyPhoneme& p = plan.phonemes[static_cast<std::size_t>(i)];
        if (p.voiced &&
            englishPhonemeIsVowel(static_cast<EnglishPhoneme>(p.symbolId)))
            found = i;
    }
    return found;
}

}  // namespace

int main(int argc, char** argv) {
    std::string wavDir;
    if (argc >= 3 && std::string(argv[1]) == "--wav-dir") wavDir = argv[2];

    // Duration bounds, monotonic timeline, valid plans.
    {
        Pipeline p;
        ProsodyConfig cfg;
        const std::string text =
            "First, we listen carefully. Then we speak clearly with energy!";
        check(runPipeline(text, cfg, p), "neutral pipeline builds");
        check(p.prosody.valid() && p.synthesisPlan.valid(),
              "plans are valid");
        check(p.prosody.phonemes.size() == p.phonemes.phonemes.size(),
              "prosody has one entry per phoneme");
        double lastEnd = 0.0;
        bool monotonic = true, bounds = true;
        for (const ProsodyPhoneme& ph : p.prosody.phonemes) {
            if (ph.startSeconds < lastEnd - 1.0e-6) monotonic = false;
            lastEnd = ph.startSeconds + ph.durationSeconds;
            if (!(ph.durationSeconds >= 0.019 && ph.durationSeconds <= 0.601))
                bounds = false;
            if (!std::isfinite(ph.pitchStartSemitones) ||
                !std::isfinite(ph.pitchEndSemitones) ||
                !std::isfinite(ph.amplitude))
                bounds = false;
        }
        check(monotonic, "phoneme times monotonic");
        check(bounds, "durations and values within bounds");
        check(p.prosody.totalDurationSeconds > 1.5 &&
                  p.synthesisPlan.durationSeconds() >
                      p.prosody.totalDurationSeconds,
              "total duration positive and synthesis adds fades");
        const long long frameAt = static_cast<long long>(p.prosody.framesAt(48000));
        const long long expectedFrames = std::llround(
            p.prosody.totalDurationSeconds * 48000.0);
        check(std::llabs(frameAt - expectedFrames) <= 1,
              "framesAt matches duration");
        // Extreme settings remain valid and bounded.
        ProsodyConfig extremeFast;
        extremeFast.speakingRate = 2.0f;
        extremeFast.pauseScale = 0.0f;
        ProsodyConfig extremeSlow;
        extremeSlow.speakingRate = 0.5f;
        extremeSlow.pauseScale = 2.0f;
        extremeFast.sanitize();
        extremeSlow.sanitize();
        check(extremeFast.valid() && extremeSlow.valid(),
              "extreme configs valid");
        Pipeline fast, slow;
        check(runPipeline(text, extremeFast, fast) &&
                  runPipeline(text, extremeSlow, slow),
              "extreme rate pipelines build");
        check(fast.prosody.valid() && slow.prosody.valid(),
              "extreme plans valid");
        bool extremeBounds = true;
        for (const ProsodyPhoneme& ph : fast.prosody.phonemes)
            if (!(ph.durationSeconds >= 0.019 && ph.durationSeconds <= 0.601))
                extremeBounds = false;
        for (const ProsodyPhoneme& ph : slow.prosody.phonemes)
            if (!(ph.durationSeconds >= 0.019 && ph.durationSeconds <= 0.601))
                extremeBounds = false;
        check(extremeBounds, "extreme durations bounded");
        check(fast.prosody.totalDurationSeconds <
                  slow.prosody.totalDurationSeconds * 0.5,
              "extreme rate changes total duration substantially");
        ProsodyConfig invalid = cfg;
        invalid.speakingRate = 9.0f;
        ProsodyPlan bad;
        std::string err;
        check(!ProsodyEngine::build(p.phonemes, p.voice, invalid, bad, &err),
              "invalid prosody config rejected before sanitize");
    }

    // Stress prominence and phrase-final lengthening.
    {
        Pipeline banana;
        ProsodyConfig cfg;
        check(runPipeline("banana", cfg, banana), "banana prosody builds");
        const int primary = findVowel(banana.prosody, true);
        const int unstressed = findVowel(banana.prosody, false);
        check(primary >= 0 && unstressed >= 0, "banana has stressed/unstressed vowels");
        if (primary >= 0 && unstressed >= 0) {
            const ProsodyPhoneme& p =
                banana.prosody.phonemes[static_cast<std::size_t>(primary)];
            const ProsodyPhoneme& u =
                banana.prosody.phonemes[static_cast<std::size_t>(unstressed)];
            check(p.durationSeconds > u.durationSeconds * 1.2,
                  "stressed vowel longer than unstressed vowel");
            check(p.amplitude > u.amplitude * 1.15f,
                  "stressed vowel amplitude stronger");
            check(p.stressProminence > u.stressProminence + 0.5f,
                  "stress prominence reflects lexical stress");
            check(std::abs(p.pitchEndSemitones - p.pitchStartSemitones) > 0.2f ||
                      p.pitchEndSemitones > 1.0f || p.pitchStartSemitones > 1.0f,
                  "stressed vowel has measurable pitch accent");
        }
        // Same word rendered: primary-vowel audio energy exceeds unstressed.
        const std::vector<float> pcm =
            renderPlan(banana.synthesisPlan, banana.voice, banana.synthConfig);
        check(!pcm.empty(), "banana audio rendered");
        // Phrase-final lengthening: last vowel duration > base (0.115*1.25? use
        // durationScale and compare final unstressed vowel with non-final).
        const int lastVowel = lastVoicedVowel(banana.prosody);
        check(lastVowel >= 0, "banana final vowel found");
        if (lastVowel >= 0) {
            const ProsodyPhoneme& lv =
                banana.prosody.phonemes[static_cast<std::size_t>(lastVowel)];
            check(lv.durationScale > 1.12f,
                  "sentence-final vowel lengthened");
            check(lv.phraseEnd && lv.sentenceEnd,
                  "sentence-final flags set on final phoneme");
        }
        Pipeline phrase;
        check(runPipeline("First, we listen.", cfg, phrase),
              "comma phrase pipeline");
        // Last phoneme ends the phrase; final vowel is lengthened even when a
        // coda consonant follows it.
        check(!phrase.prosody.phonemes.empty() &&
                  phrase.prosody.phonemes.back().phraseEnd &&
                  phrase.prosody.phonemes.back().sentenceEnd,
              "sentence-final phoneme ends phrase");
        const int last = lastVoicedVowel(phrase.prosody);
        check(last >= 0 &&
                  phrase.prosody.phonemes[last].durationScale > 1.10f,
              "phrase-final vowel lengthened");
        bool hasContinuation = false;
        for (const ProsodyPhrase& ph : phrase.prosody.phrases)
            hasContinuation = hasContinuation ||
                              ph.contour == ProsodyContour::Continuation;
        check(hasContinuation, "comma creates continuation phrase");
    }

    // Pauses and punctuation.
    {
        Pipeline p;
        ProsodyConfig cfg;
        check(runPipeline("First, we listen. Then we speak!", cfg, p),
              "punctuation pipeline");
        check(p.prosody.pauses.size() >= 2u, "punctuation pauses present");
        double comma = 0.0, sentence = 0.0;
        for (const ProsodyPause& pause : p.prosody.pauses) {
            if (pause.kind == EnglishBoundaryKind::Comma) comma = pause.durationSeconds;
            if (pause.kind == EnglishBoundaryKind::Exclamation)
                sentence = pause.durationSeconds;
        }
        check(comma > 0.0 && sentence > comma * 1.5,
              "sentence/exclamation pause longer than comma pause");
        check(p.prosody.config.pauseScale == 1.0f, "default pause scale");
        ProsodyConfig slowPause;
        slowPause.pauseScale = 2.0f;
        Pipeline p2;
        check(runPipeline("First, we listen. Then we speak!", slowPause, p2),
              "pause-scaled pipeline");
        double comma2 = 0.0;
        for (const ProsodyPause& pause : p2.prosody.pauses)
            if (pause.kind == EnglishBoundaryKind::Comma)
                comma2 = pause.durationSeconds;
        check(comma2 > comma * 1.8,
              "pauseScale scales pauses (clamped at rate)");
        bool wordPauses = false;
        for (const ProsodyPause& pause : p.prosody.pauses)
            if (pause.kind == EnglishBoundaryKind::Word) wordPauses = true;
        check(!wordPauses, "no explicit pause for plain word boundaries");
        bool monotonicPauses = true;
        double lastPauseStart = 0.0;
        for (const ProsodyPause& pause : p.prosody.pauses) {
            if (pause.startSeconds < lastPauseStart) monotonicPauses = false;
            lastPauseStart = pause.startSeconds;
        }
        check(monotonicPauses, "pauses ordered in time");
    }

    // Intonation contours and smoothness.
    {
        Pipeline statement, yesno, wh;
        ProsodyConfig cfg;
        check(runPipeline("You are ready.", cfg, statement) &&
                  runPipeline("Are you ready?", cfg, yesno) &&
                  runPipeline("What are you doing?", cfg, wh),
              "contour pipelines build");
        check(!statement.prosody.phrases.empty() &&
                  statement.prosody.phrases.back().contour ==
                      ProsodyContour::Statement,
              "declarative contour");
        check(!yesno.prosody.phrases.empty() &&
                  yesno.prosody.phrases.back().contour ==
                      ProsodyContour::YesNoQuestion,
              "yes/no question contour");
        check(!wh.prosody.phrases.empty() &&
                  wh.prosody.phrases.back().contour ==
                      ProsodyContour::WhQuestion,
              "wh question contour");
        const int sIdx = lastVoicedVowel(statement.prosody);
        const int yIdx = lastVoicedVowel(yesno.prosody);
        const int wIdx = lastVoicedVowel(wh.prosody);
        check(sIdx >= 0 && yIdx >= 0 && wIdx >= 0,
              "final vowels found for contours");
        if (sIdx >= 0 && yIdx >= 0 && wIdx >= 0) {
            const ProsodyPhoneme& s =
                statement.prosody.phonemes[static_cast<std::size_t>(sIdx)];
            const ProsodyPhoneme& y =
                yesno.prosody.phonemes[static_cast<std::size_t>(yIdx)];
            const ProsodyPhoneme& w =
                wh.prosody.phonemes[static_cast<std::size_t>(wIdx)];
            const float sSlope = s.pitchEndSemitones - s.pitchStartSemitones;
            const float ySlope = y.pitchEndSemitones - y.pitchStartSemitones;
            const float wSlope = w.pitchEndSemitones - w.pitchStartSemitones;
            check(ySlope > 0.8f && y.pitchEndSemitones > s.pitchEndSemitones + 1.0f,
                  "yes/no final rise higher than statement final");
            check(sSlope < 0.0f || s.pitchEndSemitones <
                                      s.pitchStartSemitones,
                  "declarative final fall");
            check(wSlope < 0.0f && w.pitchEndSemitones <
                                      y.pitchEndSemitones - 2.0f,
                  "wh final fall distinct from yes/no rise");
            // Wh onset is higher than statement onset (first vowel).
            const int sv = findVowel(statement.prosody, true);
            const int wv = findVowel(wh.prosody, true);
            check(sv >= 0 && wv >= 0 &&
                      wh.prosody.phonemes[static_cast<std::size_t>(wv)]
                              .pitchStartSemitones >
                          statement.prosody.phonemes[static_cast<std::size_t>(sv)]
                                  .pitchStartSemitones,
                  "wh onset prominence");
        }
        // Smooth interpolation: adjacent voiced phonemes share endpoints and
        // no abrupt pitch step inside a phrase.
        auto checkSmooth = [&](const Pipeline& p, const char* label) {
            const ProsodyPlan& plan = p.prosody;
            bool boundaryContinuous = true;
            bool slopeBounded = true;
            for (std::size_t i = 0; i + 1u < plan.phonemes.size(); ++i) {
                const ProsodyPhoneme& a = plan.phonemes[i];
                const ProsodyPhoneme& b = plan.phonemes[i + 1u];
                if (!a.voiced || !b.voiced) continue;
                if (a.phraseIndex != b.phraseIndex) continue;
                if (std::abs(a.pitchEndSemitones - b.pitchStartSemitones) > 1e-3f)
                    boundaryContinuous = false;
                for (const ProsodyPhoneme& ph : {a, b}) {
                    if (std::abs(ph.pitchEndSemitones -
                                 ph.pitchStartSemitones) > 5.0f)
                        slopeBounded = false;
                }
            }
            check(boundaryContinuous, std::string(label) + " pitch boundary continuity");
            check(slopeBounded, std::string(label) + " pitch slopes bounded");
            bool unvoicedZero = true;
            for (const ProsodyPhoneme& ph : plan.phonemes) {
                if (!ph.voiced &&
                    (ph.pitchStartSemitones != 0.0f ||
                     ph.pitchEndSemitones != 0.0f))
                    unvoicedZero = false;
            }
            check(unvoicedZero, std::string(label) + " unvoiced pitch zero");
        };
        checkSmooth(statement, "statement");
        checkSmooth(yesno, "yesno");
        checkSmooth(wh, "wh");
        // Unvoiced segments receive no voiced F0 in the synthesis plan.
        bool unvoicedPlanZero = true;
        for (const FormantSegment& seg : statement.synthesisPlan.segments) {
            if (seg.isSilence) continue;
            if (seg.target.voiced <= 0.001f &&
                (seg.pitchStartSemitones != 0.0f ||
                 seg.pitchEndSemitones != 0.0f))
                unvoicedPlanZero = false;
        }
        check(unvoicedPlanZero, "synthesis plan gates unvoiced pitch");
    }

    // Speaking-rate scaling.
    {
        Pipeline slow, normal, fast;
        ProsodyConfig s;
        s.speakingRate = 0.75f;
        ProsodyConfig n;
        ProsodyConfig f;
        f.speakingRate = 1.5f;
        const std::string text = "The quick brown fox jumps over the lazy dog.";
        check(runPipeline(text, s, slow) && runPipeline(text, n, normal) &&
                  runPipeline(text, f, fast),
              "rate pipelines build");
        check(slow.prosody.totalDurationSeconds >
                  normal.prosody.totalDurationSeconds * 1.2,
              "slower rate increases duration");
        check(fast.prosody.totalDurationSeconds <
                  normal.prosody.totalDurationSeconds * 0.8,
              "faster rate decreases duration");
        bool scaled = true;
        for (std::size_t i = 0; i < normal.prosody.phonemes.size(); ++i) {
            const double dNorm = normal.prosody.phonemes[i].durationSeconds;
            const double dSlow = slow.prosody.phonemes[i].durationSeconds;
            const double dFast = fast.prosody.phonemes[i].durationSeconds;
            if (!(dSlow > dNorm && dNorm > dFast)) scaled = false;
        }
        check(scaled, "per-phoneme durations scale with rate");
    }

    // Punctuation boundaries and style differences.
    {
        const std::string text = "The quick brown fox jumps over the lazy dog.";
        Pipeline neutral, question, emphatic, calm, excited;
        ProsodyConfig n;
        ProsodyConfig q;
        q.style = ProsodyStyle::Question;
        ProsodyConfig e;
        e.style = ProsodyStyle::Emphatic;
        ProsodyConfig c;
        c.style = ProsodyStyle::Calm;
        ProsodyConfig x;
        x.style = ProsodyStyle::Excited;
        check(runPipeline(text, n, neutral) &&
                  runPipeline(text, q, question) &&
                  runPipeline(text, e, emphatic) &&
                  runPipeline(text, c, calm) &&
                  runPipeline(text, x, excited),
              "style pipelines build");
        check(excited.prosody.totalDurationSeconds <
                  neutral.prosody.totalDurationSeconds &&
                  neutral.prosody.totalDurationSeconds <
                      calm.prosody.totalDurationSeconds,
              "style rate/duration ordering");
        check(!question.prosody.phrases.empty() &&
                  question.prosody.phrases.back().contour ==
                      ProsodyContour::YesNoQuestion,
              "Question style forces question contour");

        auto averagePitch = [](const ProsodyPlan& plan) {
            double sum = 0.0;
            std::size_t count = 0;
            for (const ProsodyPhoneme& ph : plan.phonemes)
                if (ph.voiced) {
                    sum += 0.5 * (ph.pitchStartSemitones + ph.pitchEndSemitones);
                    ++count;
                }
            return count ? sum / count : 0.0;
        };
        auto rmsAmp = [](const ProsodyPlan& plan) {
            double sum = 0.0;
            std::size_t count = 0;
            for (const ProsodyPhoneme& ph : plan.phonemes) {
                sum += ph.amplitude;
                ++count;
            }
            return count ? sum / count : 0.0;
        };
        auto pitchSpan = [](const ProsodyPlan& plan) {
            double lo = 1e9, hi = -1e9;
            for (const ProsodyPhoneme& ph : plan.phonemes)
                if (ph.voiced) {
                    lo = std::min(lo, static_cast<double>(ph.pitchStartSemitones));
                    lo = std::min(lo, static_cast<double>(ph.pitchEndSemitones));
                    hi = std::max(hi, static_cast<double>(ph.pitchStartSemitones));
                    hi = std::max(hi, static_cast<double>(ph.pitchEndSemitones));
                }
            return hi - lo;
        };
        check(std::abs(pitchSpan(excited.prosody)) >
                  std::abs(pitchSpan(neutral.prosody)) &&
                  std::abs(pitchSpan(neutral.prosody)) >
                      std::abs(pitchSpan(calm.prosody)),
              "style pitch span ordering");
        check(rmsAmp(excited.prosody) > rmsAmp(neutral.prosody) &&
                  rmsAmp(neutral.prosody) > rmsAmp(calm.prosody),
              "style intensity ordering");
        check(std::abs(averagePitch(neutral.prosody)) >= 0.0,
              "average pitch finite");
        // Pause style scaling.
        double neutralPause = neutral.prosody.pauses.empty()
            ? 0.0 : neutral.prosody.pauses.front().durationSeconds;
        double calmPause = calm.prosody.pauses.empty()
            ? 0.0 : calm.prosody.pauses.front().durationSeconds;
        double excitedPause = excited.prosody.pauses.empty()
            ? 0.0 : excited.prosody.pauses.front().durationSeconds;
        check(calmPause > neutralPause && neutralPause > excitedPause,
              "style pause ordering");
        // Actual audio differences and deterministic output.
        const std::vector<float> nPcm =
            renderPlan(neutral.synthesisPlan, neutral.voice,
                       neutral.synthConfig);
        const std::vector<float> xPcm =
            renderPlan(excited.synthesisPlan, excited.voice,
                       excited.synthConfig);
        const std::vector<float> cPcm =
            renderPlan(calm.synthesisPlan, calm.voice, calm.synthConfig);
        const std::vector<float> n2 =
            renderPlan(neutral.synthesisPlan, neutral.voice,
                       neutral.synthConfig);
        check(samePcm(nPcm, n2), "deterministic rendered output");
        check(!nPcm.empty() && !xPcm.empty() && !cPcm.empty(),
              "style audio rendered");
        check(nPcm.size() > xPcm.size() && cPcm.size() > nPcm.size(),
              "rendered audio length reflects style rate");
        check(!samePcm(nPcm, xPcm) && !samePcm(nPcm, cPcm),
              "style changes generated audio");
        const Stats ns = statsOf(nPcm), xs = statsOf(xPcm), cs = statsOf(cPcm);
        check(ns.finite && xs.finite && cs.finite,
              "style audio finite");
        check(ns.peak <= neutral.synthConfig.outputLimit + 1e-4 &&
                  xs.peak <= excited.synthConfig.outputLimit + 1e-4 &&
                  cs.peak <= calm.synthConfig.outputLimit + 1e-4,
              "style audio bounded");
        check(xs.rms > cs.rms, "excited rendered RMS greater than calm");
        // Question vs statement actual audio differs.
        const std::vector<float> stPcm = renderPlan(
            neutral.synthesisPlan, neutral.voice, neutral.synthConfig);
        const std::vector<float> qPcm = renderPlan(
            question.synthesisPlan, question.voice, question.synthConfig);
        check(!samePcm(stPcm, qPcm) && qPcm.size() != stPcm.size(),
              "question style changes generated audio");
    }

    // Streaming block continuity and safe cancellation.
    {
        Pipeline p;
        ProsodyConfig cfg;
        cfg.style = ProsodyStyle::Emphatic;
        check(runPipeline("Hello, world! The quick brown fox jumps.", cfg, p),
              "streaming prosody plan builds");
        const std::vector<float> whole =
            renderPlan(p.synthesisPlan, p.voice, p.synthConfig,
                       static_cast<std::size_t>(p.synthesisPlan.totalFrames));
        const std::vector<float> b64 =
            renderPlan(p.synthesisPlan, p.voice, p.synthConfig, 64);
        const std::vector<float> b480 =
            renderPlan(p.synthesisPlan, p.voice, p.synthConfig, 480);
        check(samePcm(whole, b64) && samePcm(whole, b480),
              "prosody output block-size invariant");
        FormantSynthesizer synth;
        std::string err;
        check(synth.prepare(p.synthesisPlan, p.voice, p.synthConfig, &err),
              "prosody synth prepare");
        std::vector<float> block(480, 0.0f);
        check(synth.renderBlock(block.data(), block.size()) == 480u,
              "render before cancellation");
        synth.cancel();
        std::fill(block.begin(), block.end(), 4.0f);
        check(synth.renderBlock(block.data(), block.size()) == 0u &&
                  std::all_of(block.begin(), block.end(),
                              [](float v) { return v == 0.0f; }),
              "cancelled prosody speech outputs silence");
        std::cerr << "";
    }

    if (!wavDir.empty()) {
        std::error_code ec;
        std::filesystem::create_directories(wavDir, ec);
        struct Item { const char* name; const char* text; ProsodyStyle style; };
        const Item items[] = {
            {"statement", "You are ready.", ProsodyStyle::Neutral},
            {"yes_no_question", "Are you ready?", ProsodyStyle::Neutral},
            {"wh_question", "What are you doing?", ProsodyStyle::Neutral},
            {"emphatic", "The quick brown fox jumps.", ProsodyStyle::Emphatic},
            {"calm", "The quick brown fox jumps.", ProsodyStyle::Calm},
            {"excited", "The quick brown fox jumps.", ProsodyStyle::Excited},
        };
        for (const Item& item : items) {
            Pipeline p;
            ProsodyConfig cfg;
            cfg.style = item.style;
            if (!runPipeline(item.text, cfg, p)) continue;
            const std::vector<float> pcm =
                renderPlan(p.synthesisPlan, p.voice, p.synthConfig);
            std::string err;
            WavCodec::writeMono16(wavDir + "/" + item.name + ".wav", pcm,
                                  p.synthConfig.sampleRate, &err);
        }
    }

    // Measured performance (prosody planning + rendering).
    {
        const std::string text =
            "The quick brown fox jumps over the lazy dog, and then it rests.";
        Pipeline p;
        ProsodyConfig cfg;
        check(runPipeline(text, cfg, p), "benchmark pipeline builds");
        const int iterations = 9;
        std::vector<double> planMs, renderMs;
        for (int i = 0; i < iterations; ++i) {
            EnglishPronunciationPlan pp;
            std::string err;
            EnglishPhonemeEngine::analyze(text, pp, &err);
            const auto t0 = std::chrono::steady_clock::now();
            ProsodyPlan plan;
            ProsodyEngine::build(pp, p.voice, cfg, plan, &err);
            FormantSynthesisPlan sp;
            ProsodyEngine::applyToFormantPlan(plan, pp, p.voice, p.synthConfig,
                                              sp, &err);
            const auto t1 = std::chrono::steady_clock::now();
            FormantSynthesizer synth;
            synth.prepare(sp, p.voice, p.synthConfig, &err);
            std::vector<float> block(480, 0.0f);
            while (synth.renderBlock(block.data(), block.size()) > 0u) {}
            const auto t2 = std::chrono::steady_clock::now();
            planMs.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
            renderMs.push_back(std::chrono::duration<double, std::milli>(t2 - t1).count());
        }
        std::sort(planMs.begin(), planMs.end());
        std::sort(renderMs.begin(), renderMs.end());
        const double medianPlan = planMs[planMs.size() / 2u];
        const double medianRender = renderMs[renderMs.size() / 2u];
        const double audioMs = p.synthesisPlan.durationSeconds() * 1000.0;
        std::cout << "BENCH prosodyPlanMs=" << medianPlan
                  << " synthMs=" << medianRender
                  << " totalMs=" << medianPlan + medianRender
                  << " audioMs=" << audioMs
                  << " realTimeFactor=" << (medianPlan + medianRender) / audioMs
                  << " iterations=" << iterations << "\n";
        std::cout << ProsodyEngine::describePlan(p.prosody);
    }

    std::cout << (gFailures == 0 ? "PASS" : "FAIL")
              << " checks=" << gChecks << " failures=" << gFailures << "\n";
    return gFailures == 0 ? 0 : 1;
}
