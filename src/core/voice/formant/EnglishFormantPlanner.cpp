#include "src/core/voice/formant/EnglishFormantPlanner.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "src/core/voice/formant/EnglishFormantTable.hpp"
#include "src/core/voice/phoneme/EnglishBoundaryKind.hpp"

namespace {

constexpr double kTwoPi = 6.28318530717958647692;

float clampFloat(float value, float lo, float hi) {
    if (!std::isfinite(value)) return lo;
    return std::clamp(value, lo, hi);
}

uint32_t fnv1a(const std::string& text) {
    uint32_t hash = 2166136261u;
    for (unsigned char c : text) {
        hash ^= c;
        hash *= 16777619u;
    }
    return hash;
}

}  // namespace

uint32_t EnglishFormantPlanner::seedForText(const std::string& text) {
    return fnv1a(text);
}

bool EnglishFormantPlanner::build(const EnglishPronunciationPlan& phonemePlan,
                                  const FormantVoice& inputVoice,
                                  const FormantSynthConfig& inputConfig,
                                  FormantSynthesisPlan& out,
                                  std::string* error) {
    out = FormantSynthesisPlan{};
    FormantSynthConfig config = inputConfig;
    if (!config.valid(error)) return false;
    FormantVoice voice = inputVoice;
    voice.sanitize();
    if (!EnglishFormantTable::validate(error)) return false;
    if (!phonemePlan.hasWords() || phonemePlan.phonemes.empty()) {
        if (error) *error = "phoneme plan has no phonemes";
        return false;
    }
    if (phonemePlan.stress.size() != phonemePlan.phonemes.size()) {
        if (error) *error = "phoneme plan stress vector mismatch";
        return false;
    }
    const std::size_t n = phonemePlan.phonemes.size();
    const double sampleRate = static_cast<double>(config.sampleRate);
    const double rate = std::clamp(static_cast<double>(voice.speakingRate), 0.5, 2.0);

    // Boundary/pause maps keyed by flat phoneme index (end of word/phrase).
    std::vector<double> pauseAt(n + 1u, 0.0);
    std::vector<EnglishBoundaryKind> sentenceEndKindAt(n + 1u,
                                                       EnglishBoundaryKind::Word);
    std::vector<bool> sentenceEndAt(n + 1u, false);
    for (const EnglishBoundaryMarker& b : phonemePlan.boundaries) {
        const std::size_t index = std::min<std::size_t>(b.phonemeIndex, n);
        if (b.pauseSeconds > 0.0)
            pauseAt[index] = std::max(pauseAt[index], b.pauseSeconds);
        if (b.sentenceEnd && englishBoundaryIsSentence(b.kind)) {
            sentenceEndAt[index] = true;
            sentenceEndKindAt[index] = b.kind;
        }
    }
    // Sentence ranges in the flat phoneme stream.
    std::vector<std::size_t> sentenceStart(n, 0u);
    std::vector<std::size_t> sentenceEnd(n, n);
    std::vector<EnglishBoundaryKind> sentenceKind(n, EnglishBoundaryKind::Sentence);
    std::vector<std::size_t> sentenceStarts;
    std::vector<std::size_t> sentenceEnds;
    std::vector<EnglishBoundaryKind> sentenceKinds;
    std::size_t start = 0u;
    for (std::size_t idx = 1u; idx <= n; ++idx) {
        bool endsHere = sentenceEndAt[idx];
        if (!endsHere && idx < n) continue;
        if (idx < n && !endsHere) continue;
        if (!endsHere && idx == n) {
            // Unterminated final sentence.
            if (start < n) {
                sentenceStarts.push_back(start);
                sentenceEnds.push_back(n);
                sentenceKinds.push_back(EnglishBoundaryKind::Sentence);
            }
            break;
        }
        if (start < idx) {
            sentenceStarts.push_back(start);
            sentenceEnds.push_back(idx);
            sentenceKinds.push_back(sentenceEndKindAt[idx] ==
                                            EnglishBoundaryKind::Word
                                        ? EnglishBoundaryKind::Sentence
                                        : sentenceEndKindAt[idx]);
        }
        start = idx;
        while (idx < n && sentenceEndAt[idx] && idx > start) {
            // Avoid duplicate marker at same index (only first boundary ends
            // the sentence; subsequent punctuation at same phoneme index
            // belongs to the next empty span and is skipped).
            break;
        }
    }
    for (std::size_t s = 0; s < sentenceStarts.size(); ++s) {
        for (std::size_t p = sentenceStarts[s]; p < sentenceEnds[s]; ++p) {
            sentenceStart[p] = sentenceStarts[s];
            sentenceEnd[p] = sentenceEnds[s];
            sentenceKind[p] = sentenceKinds[s];
        }
    }
    // Word starts for diagnostics/markers.
    std::vector<bool> wordStart(n, false);
    for (const EnglishWordPronunciation& word : phonemePlan.words) {
        if (word.startPhoneme < n)
            wordStart[word.startPhoneme] = true;
    }

    auto appendSilence = [&](double seconds) {
        if (seconds <= 0.0) return;
        const uint64_t frames = std::max<uint64_t>(
            1u, static_cast<uint64_t>(std::llround(seconds * sampleRate)));
        FormantSegment seg;
        seg.symbolId = 0u;
        seg.frameCount = static_cast<uint32_t>(
            std::min<uint64_t>(frames, 0xFFFFFFFFu));
        seg.isSilence = true;
        seg.target.f1 = 500.0f; seg.target.f2 = 1500.0f;
        seg.target.f3 = 2500.0f; seg.target.f4 = 3500.0f;
        seg.target.voiced = 0.0f; seg.target.noise = 0.0f;
        seg.target.burst = 0.0f; seg.target.closure = 0.0f;
        seg.target.amplitude = 0.0f;
        seg.amplitude = 0.0f;
        seg.pitchStartSemitones = 0.0f;
        seg.pitchEndSemitones = 0.0f;
        out.segments.push_back(seg);
    };

    appendSilence(0.015);
    uint64_t cursor = out.segments.empty() ? 0u : out.segments.back().frameCount;
    if (!out.segments.empty()) out.segments.back().startFrame = 0u;

    const double effectiveRange =
        static_cast<double>(voice.pitchRangeSemitones) *
        (0.85 + 0.15 * static_cast<double>(voice.pitchVariation));
    for (std::size_t i = 0; i < n; ++i) {
        const EnglishPhoneme phoneme = phonemePlan.phonemes[i];
        const FormantPhonemeParams& baseParams =
            EnglishFormantTable::params(phoneme);
        const PhonemeStress stress = phonemePlan.stress[i];
        const bool vowel = englishPhonemeIsVowel(phoneme);
        double duration = baseParams.durationSeconds / rate;
        if (vowel) {
            if (stress == PhonemeStress::Primary) duration *= 1.25;
            else if (stress == PhonemeStress::Secondary) duration *= 1.10;
            else duration *= 0.85;
        }
        if (i + 1u < n && wordStart[i + 1u]) duration *= 1.02;
        if (i + 1u == sentenceEnd[i] && !sentenceEndAt[i + 1u])
            duration *= 1.10;
        if (sentenceEndAt[i + 1u] || i + 1u == sentenceEnd[i])
            duration *= 1.06;
        duration = std::clamp(duration, 0.025, 0.60);
        const uint64_t frames = std::max<uint64_t>(
            1u, static_cast<uint64_t>(std::llround(duration * sampleRate)));

        const std::size_t sentenceBegin = sentenceStart[i];
        const std::size_t sentenceFinish = sentenceEnd[i];
        const double span = static_cast<double>(
            std::max<std::size_t>(1u, sentenceFinish > sentenceBegin
                                         ? sentenceFinish - sentenceBegin - 1u
                                         : 1u));
        const double frac = static_cast<double>(i - sentenceBegin) / span;
        double semis = (0.06 - 0.14 * frac) * effectiveRange;
        const EnglishBoundaryKind kind = sentenceKind[i];
        if (kind == EnglishBoundaryKind::Exclamation)
            semis += 0.08 * effectiveRange;
        double accent = 0.0;
        if (vowel) {
            if (stress == PhonemeStress::Primary)
                accent = 0.34 * effectiveRange;
            else if (stress == PhonemeStress::Secondary)
                accent = 0.16 * effectiveRange;
        }
        // Terminal tone applies to the last vowel (or last voiced segment) of
        // the sentence.
        double terminal = 0.0;
        if (i + 1u == sentenceFinish && sentenceFinish > sentenceBegin) {
            bool isLastVowel = true;
            for (std::size_t k = i + 1u; k < sentenceFinish; ++k)
                if (englishPhonemeIsVowel(phonemePlan.phonemes[k])) {
                    isLastVowel = false;
                    break;
                }
            if (isLastVowel) {
                if (kind == EnglishBoundaryKind::Question)
                    terminal += 0.42 * effectiveRange;
                else if (kind == EnglishBoundaryKind::Exclamation)
                    terminal += 0.18 * effectiveRange;
                else
                    terminal -= 0.12 * effectiveRange;
            }
        }
        FormantSegment seg;
        seg.symbolId = static_cast<uint16_t>(phoneme);
        seg.frameCount = static_cast<uint32_t>(
            std::min<uint64_t>(frames, 0xFFFFFFFFu));
        seg.target = baseParams;
        seg.stress = stress == PhonemeStress::Primary ? 1.0f
                    : stress == PhonemeStress::Secondary ? 0.5f : 0.0f;
        seg.pitchStartSemitones = static_cast<float>(
            clampFloat(static_cast<float>(semis + accent * 0.45),
                       -24.0f, 24.0f));
        seg.pitchEndSemitones = static_cast<float>(
            clampFloat(static_cast<float>(semis + accent + terminal),
                       -24.0f, 24.0f));
        double amp = baseParams.amplitude;
        if (stress == PhonemeStress::Primary) amp *= 1.10;
        else if (stress == PhonemeStress::Secondary) amp *= 1.04;
        else if (vowel) amp *= 0.90;
        seg.amplitude = static_cast<float>(clampFloat(
            static_cast<float>(amp), 0.0f, 1.5f));
        seg.isSilence = false;
        seg.wordStart = wordStart[i];
        seg.sentenceEnd = (i + 1u == sentenceFinish);
        out.segments.push_back(seg);

        const double pause = pauseAt[i + 1u] / rate;
        if (pause > 0.0) {
            appendSilence(std::min(pause, 1.5));
        }
    }
    appendSilence(0.025);
    cursor = 0u;
    for (FormantSegment& seg : out.segments) {
        seg.startFrame = cursor;
        cursor += seg.frameCount;
    }
    out.sampleRate = config.sampleRate;
    out.totalFrames = cursor;
    out.seed = fnv1a(phonemePlan.spokenText + "|" + std::to_string(
        static_cast<int>(std::lround(voice.baseF0Hz * 100.0f))) + "|" +
        std::to_string(config.sampleRate));
    if (out.seed == 0u) out.seed = 1u;
    if (!out.valid()) {
        if (error) *error = "planner produced invalid synthesis plan";
        return false;
    }
    return true;
}
