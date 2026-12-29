#include "src/core/voice/prosody/ProsodyEngine.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

#include "src/core/voice/coarticulation/CoarticulationModel.hpp"
#include "src/core/voice/expressive/ExpressiveCueAnalyzer.hpp"
#include "src/core/voice/expressive/ExpressiveDeliveryModel.hpp"
#include "src/core/voice/tract/VocalTractModel.hpp"
#include "src/core/voice/formant/EnglishFormantTable.hpp"
#include "src/core/voice/phoneme/EnglishBoundaryKind.hpp"
#include "src/core/voice/phoneme/EnglishPhoneme.hpp"

namespace {

struct StyleParams {
    float rateScale = 1.0f;
    float pitchRangeScale = 1.0f;
    float intensityScale = 1.0f;
    float pauseScale = 1.0f;
    float stressDurationScale = 1.0f;
    float stressPitchScale = 1.0f;
    float stressIntensityScale = 1.0f;
    float terminalScale = 1.0f;
    float continuationRiseScale = 1.0f;
    float declinationScale = 1.0f;
    float pitchOffsetRange = 0.0f;
    bool forceFinalYesNoQuestion = false;
};

StyleParams styleParams(ProsodyStyle style) {
    StyleParams p;
    switch (style) {
        case ProsodyStyle::Neutral:
            break;
        case ProsodyStyle::Question:
            p.rateScale = 0.97f;
            p.pitchRangeScale = 1.05f;
            p.intensityScale = 1.02f;
            p.pauseScale = 1.05f;
            p.terminalScale = 1.05f;
            p.continuationRiseScale = 1.10f;
            p.declinationScale = 0.90f;
            p.forceFinalYesNoQuestion = true;
            break;
        case ProsodyStyle::Emphatic:
            p.rateScale = 0.95f;
            p.pitchRangeScale = 1.15f;
            p.intensityScale = 1.20f;
            p.pauseScale = 1.10f;
            p.stressDurationScale = 1.10f;
            p.stressPitchScale = 1.25f;
            p.stressIntensityScale = 1.15f;
            p.terminalScale = 1.10f;
            p.declinationScale = 1.05f;
            break;
        case ProsodyStyle::Calm:
            p.rateScale = 0.85f;
            p.pitchRangeScale = 0.75f;
            p.intensityScale = 0.85f;
            p.pauseScale = 1.25f;
            p.stressDurationScale = 0.92f;
            p.stressPitchScale = 0.80f;
            p.stressIntensityScale = 0.88f;
            p.terminalScale = 0.85f;
            p.continuationRiseScale = 0.85f;
            p.declinationScale = 0.80f;
            p.pitchOffsetRange = -0.04f;
            break;
        case ProsodyStyle::Excited:
            p.rateScale = 1.15f;
            p.pitchRangeScale = 1.35f;
            p.intensityScale = 1.25f;
            p.pauseScale = 0.80f;
            p.stressDurationScale = 0.95f;
            p.stressPitchScale = 1.20f;
            p.stressIntensityScale = 1.15f;
            p.terminalScale = 1.05f;
            p.continuationRiseScale = 1.20f;
            p.declinationScale = 1.10f;
            p.pitchOffsetRange = 0.06f;
            break;
        case ProsodyStyle::Count:
            break;
    }
    return p;
}

float clampF(float value, float lo, float hi) {
    if (!std::isfinite(value)) return lo;
    return std::clamp(value, lo, hi);
}

double clampD(double value, double lo, double hi) {
    if (!std::isfinite(value)) return lo;
    return std::clamp(value, lo, hi);
}

double smoothstep(double t) {
    t = clampD(t, 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

bool isWhWord(const std::string& word) {
    return word == "who" || word == "what" || word == "where" ||
           word == "when" || word == "why" || word == "how" ||
           word == "which" || word == "whose" || word == "whom";
}

bool isFunctionWord(const std::string& word) {
    static const char* const kWords[] = {
        "a", "an", "the", "to", "of", "and", "or", "in", "on", "at", "for",
        "from", "with", "as", "is", "are", "was", "were", "be", "been", "am",
        "do", "does", "did", "have", "has", "had", "can", "could", "will",
        "would", "shall", "should", "may", "might", "must", "you", "he",
        "she", "it", "we", "they", "i", "me", "him", "her", "us", "them",
        "my", "your", "his", "its", "our", "their", "this", "that", "these",
        "those", "there"};
    for (const char* candidate : kWords)
        if (word == candidate) return true;
    return false;
}

uint32_t fnv1a(const std::string& text) {
    uint32_t h = 2166136261u;
    for (unsigned char c : text) {
        h ^= c;
        h *= 16777619u;
    }
    return h;
}

struct SyllableInfo {
    uint32_t firstPhoneme = 0;
    uint32_t phonemeCount = 0;
    uint32_t vowelPhoneme = 0;
    PhonemeStress stress = PhonemeStress::None;
    double startSeconds = 0.0;
    double endSeconds = 0.0;
};

struct AccentBump {
    double center = 0.0;
    double sigma = 0.06;
    double height = 0.0;
};

struct PauseSpec {
    bool active = false;
    double baseSeconds = 0.0;
    EnglishBoundaryKind kind = EnglishBoundaryKind::Comma;
    bool sentenceEnd = false;
    bool ellipsis = false;
};

double defaultPauseForKind(EnglishBoundaryKind kind) {
    switch (kind) {
        case EnglishBoundaryKind::Comma: return 0.12;
        case EnglishBoundaryKind::Clause: return 0.20;
        case EnglishBoundaryKind::Sentence: return 0.30;
        case EnglishBoundaryKind::Question: return 0.32;
        case EnglishBoundaryKind::Exclamation: return 0.30;
        default: return 0.0;
    }
}

int boundaryPriority(EnglishBoundaryKind kind) {
    switch (kind) {
        case EnglishBoundaryKind::Exclamation: return 5;
        case EnglishBoundaryKind::Question: return 4;
        case EnglishBoundaryKind::Sentence: return 3;
        case EnglishBoundaryKind::Clause: return 2;
        case EnglishBoundaryKind::Comma: return 1;
        default: return 0;
    }
}

FormantSegment makeSilenceSegment(double seconds, int sampleRate, bool sentenceEnd) {
    FormantSegment seg;
    seg.symbolId = 0u;
    const uint64_t frames = std::max<uint64_t>(
        1u, static_cast<uint64_t>(std::llround(std::max(0.001, seconds) *
                                               sampleRate)));
    seg.frameCount = static_cast<uint32_t>(
        std::min<uint64_t>(frames, 0xFFFFFFFFu));
    seg.isSilence = true;
    seg.sentenceEnd = sentenceEnd;
    seg.target.f1 = 500.0f;
    seg.target.f2 = 1500.0f;
    seg.target.f3 = 2500.0f;
    seg.target.f4 = 3500.0f;
    seg.target.voiced = 0.0f;
    seg.target.noise = 0.0f;
    seg.target.burst = 0.0f;
    seg.target.closure = 0.0f;
    seg.target.amplitude = 0.0f;
    seg.amplitude = 0.0f;
    return seg;
}

}  // namespace

bool ProsodyEngine::build(const EnglishPronunciationPlan& phonemePlan,
                          const FormantVoice& inputVoice,
                          ProsodyPlan& out, std::string* error) {
    ProsodyConfig config;
    return build(phonemePlan, inputVoice, config, out, error);
}

bool ProsodyEngine::build(const EnglishPronunciationPlan& phonemePlan,
                          const FormantVoice& inputVoice,
                          const ProsodyConfig& inputConfig,
                          ProsodyPlan& out, std::string* error) {
    out = ProsodyPlan{};
    ProsodyConfig config = inputConfig;
    if (!config.valid(error)) return false;
    config.sanitize();
    FormantVoice voice = inputVoice;
    voice.sanitize();
    if (!englishPhonemeIsValid(static_cast<EnglishPhoneme>(0)) ||
        phonemePlan.phonemes.empty() || phonemePlan.words.empty() ||
        phonemePlan.stress.size() != phonemePlan.phonemes.size()) {
        if (error) *error = "invalid or empty phoneme plan";
        return false;
    }
    if (!EnglishFormantTable::validate(error)) return false;
    const std::size_t n = phonemePlan.phonemes.size();
    const StyleParams sp = styleParams(config.style);
    ExpressiveCues cues;
    ExpressiveDiagnostics expressiveDiag;
    if (config.expressive.inferFromPunctuation)
        cues = ExpressiveCueAnalyzer::analyze(phonemePlan);
    const ExpressiveParams expr = ExpressiveDeliveryModel::resolve(
        config.expressive,
        config.expressive.inferFromPunctuation ? &cues : nullptr,
        &expressiveDiag);
    const double effectiveRate = clampD(
        static_cast<double>(config.speakingRate) *
            static_cast<double>(voice.speakingRate) *
            static_cast<double>(sp.rateScale) *
            static_cast<double>(expr.rateScale),
        0.5, 2.5);
    const double effectiveRange = clampD(
        static_cast<double>(voice.pitchRangeSemitones) *
            static_cast<double>(config.pitchRangeScale) *
            static_cast<double>(sp.pitchRangeScale) *
            static_cast<double>(expr.pitchRangeScale),
        0.0, 24.0);

    // Per-phoneme linguistic mapping.
    std::vector<uint32_t> wordOf(n, 0u), sentenceOf(n, 0u), syllableOf(n, 0u);
    std::vector<bool> wordStart(n, false), wordEnd(n, false);
    std::vector<SyllableInfo> syllables;
    std::uint32_t maxSentence = 0u;
    for (std::size_t wi = 0; wi < phonemePlan.words.size(); ++wi) {
        const EnglishWordPronunciation& word = phonemePlan.words[wi];
        const std::size_t start = word.startPhoneme;
        if (start >= n) continue;
        const std::size_t count = std::min(word.phonemes.size(), n - start);
        uint32_t sentence = 0u;
        if (word.tokenIndex < phonemePlan.tokens.size())
            sentence = phonemePlan.tokens[word.tokenIndex].sentenceIndex;
        maxSentence = std::max(maxSentence, sentence);
        for (std::size_t k = 0; k < count; ++k) {
            wordOf[start + k] = static_cast<uint32_t>(wi);
            sentenceOf[start + k] = sentence;
            wordStart[start + k] = (k == 0u);
            wordEnd[start + k] = (k + 1u == count);
        }
        for (const EnglishSyllable& syllable : word.syllables) {
            if (syllable.startPhoneme >= count) continue;
            const std::size_t sStart = start + syllable.startPhoneme;
            const std::size_t sCount = std::min<std::size_t>(
                syllable.phonemeCount, n - sStart);
            if (sCount == 0u) continue;
            SyllableInfo info;
            info.firstPhoneme = static_cast<uint32_t>(sStart);
            info.phonemeCount = static_cast<uint32_t>(sCount);
            info.stress = syllable.stress;
            info.vowelPhoneme = static_cast<uint32_t>(sStart);
            bool foundVowel = false;
            for (std::size_t k = 0; k < sCount; ++k) {
                const std::size_t p = sStart + k;
                syllableOf[p] = static_cast<uint32_t>(syllables.size());
                if (!foundVowel &&
                    englishPhonemeIsVowel(phonemePlan.phonemes[p])) {
                    info.vowelPhoneme = static_cast<uint32_t>(p);
                    foundVowel = true;
                }
            }
            if (!foundVowel) {
                info.stress = PhonemeStress::None;
            }
            syllables.push_back(info);
        }
    }
    // Closed-class function words lose citation stress in connected speech
    // (weak forms); content words and wh-words retain lexical stress.
    std::vector<PhonemeStress> effectiveStress = phonemePlan.stress;
    std::vector<bool> wordIsFunction(phonemePlan.words.size(), false);
    for (std::size_t wi = 0; wi < phonemePlan.words.size(); ++wi)
        wordIsFunction[wi] = isFunctionWord(phonemePlan.words[wi].word);
    for (std::size_t i = 0; i < n; ++i) {
        const uint32_t wi = wordOf[i];
        if (wi < wordIsFunction.size() && wordIsFunction[wi] &&
            englishPhonemeIsVowel(phonemePlan.phonemes[i]) &&
            effectiveStress[i] == PhonemeStress::Primary) {
            effectiveStress[i] = PhonemeStress::None;
        }
    }
    for (SyllableInfo& syllable : syllables) {
        if (syllable.vowelPhoneme < effectiveStress.size())
            syllable.stress = effectiveStress[syllable.vowelPhoneme];
    }

    // Ensure every phoneme has a syllable even if frontend omitted one.
    for (std::size_t i = 0; i < n; ++i) {
        bool found = false;
        for (const SyllableInfo& s : syllables)
            if (i >= s.firstPhoneme && i < s.firstPhoneme + s.phonemeCount) {
                found = true;
                break;
            }
        if (!found) {
            SyllableInfo info;
            info.firstPhoneme = static_cast<uint32_t>(i);
            info.phonemeCount = 1u;
            info.vowelPhoneme = static_cast<uint32_t>(i);
            info.stress = effectiveStress[i];
            syllables.push_back(info);
            syllableOf[i] = static_cast<uint32_t>(syllables.size() - 1u);
        }
    }

    // Sentence terminal kinds and question type.
    std::vector<EnglishBoundaryKind> sentenceEndKind(maxSentence + 1u,
                                                     EnglishBoundaryKind::Sentence);
    std::vector<bool> hasSentenceEnd(maxSentence + 1u, false);
    for (const EnglishBoundaryMarker& b : phonemePlan.boundaries) {
        if (!b.sentenceEnd || !englishBoundaryIsSentence(b.kind)) continue;
        uint32_t sentence = 0u;
        if (b.tokenIndex < phonemePlan.tokens.size())
            sentence = phonemePlan.tokens[b.tokenIndex].sentenceIndex;
        if (sentence > maxSentence) continue;
        sentenceEndKind[sentence] = b.kind;
        hasSentenceEnd[sentence] = true;
    }
    std::vector<ProsodyContour> sentenceContour(maxSentence + 1u,
                                                ProsodyContour::Statement);
    for (std::size_t s = 0; s <= maxSentence; ++s) {
        EnglishBoundaryKind kind = hasSentenceEnd[s]
            ? sentenceEndKind[s] : EnglishBoundaryKind::Sentence;
        ProsodyContour contour = ProsodyContour::Statement;
        if (kind == EnglishBoundaryKind::Question) {
            bool wh = false;
            bool foundFirstWord = false;
            for (const EnglishToken& token : phonemePlan.tokens) {
                if (token.sentenceIndex != s || !token.isWordLike()) continue;
                if (!foundFirstWord) {
                    foundFirstWord = true;
                    wh = isWhWord(token.normalized);
                    break;
                }
            }
            contour = wh ? ProsodyContour::WhQuestion
                         : ProsodyContour::YesNoQuestion;
        } else if (kind == EnglishBoundaryKind::Exclamation) {
            contour = ProsodyContour::Exclamation;
        } else {
            contour = ProsodyContour::Statement;
        }
        sentenceContour[s] = contour;
    }
    if (sp.forceFinalYesNoQuestion && !hasSentenceEnd.empty()) {
        std::size_t lastSentence = 0u;
        for (std::size_t i = 0; i < n; ++i)
            lastSentence = std::max<std::size_t>(lastSentence, sentenceOf[i]);
        if (sentenceContour[lastSentence] == ProsodyContour::Statement)
            sentenceContour[lastSentence] = ProsodyContour::YesNoQuestion;
    }

    // Sentence ranges and comma/clause cut points.
    std::vector<int> sentenceFirst(maxSentence + 1u, -1);
    std::vector<int> sentenceLast(maxSentence + 1u, -1);
    for (std::size_t i = 0; i < n; ++i) {
        const std::size_t s = sentenceOf[i];
        if (sentenceFirst[s] < 0) sentenceFirst[s] = static_cast<int>(i);
        sentenceLast[s] = static_cast<int>(i);
    }
    std::vector<EnglishBoundaryKind> cutKindAfter(n + 1u,
                                                  EnglishBoundaryKind::Word);
    std::vector<PauseSpec> pauseSpecs(n + 1u);
    for (const EnglishBoundaryMarker& b : phonemePlan.boundaries) {
        if (b.kind == EnglishBoundaryKind::Word) continue;
        const std::size_t idx = std::min<std::size_t>(b.phonemeIndex, n);
        if (b.kind == EnglishBoundaryKind::Comma ||
            b.kind == EnglishBoundaryKind::Clause) {
            if (boundaryPriority(b.kind) > boundaryPriority(cutKindAfter[idx]))
                cutKindAfter[idx] = b.kind;
        }
        if (b.pauseSeconds > 0.0 || englishBoundaryIsSentence(b.kind)) {
            const double base = b.pauseSeconds > 0.0
                ? b.pauseSeconds : defaultPauseForKind(b.kind);
            PauseSpec& slot = pauseSpecs[idx];
            if (!slot.active ||
                boundaryPriority(b.kind) >= boundaryPriority(slot.kind)) {
                slot.active = true;
                slot.baseSeconds = std::max(slot.baseSeconds, base);
                slot.kind = b.kind;
                slot.sentenceEnd = slot.sentenceEnd || b.sentenceEnd;
            } else {
                slot.baseSeconds = std::max(slot.baseSeconds, base);
                slot.sentenceEnd = slot.sentenceEnd || b.sentenceEnd;
            }
            if (b.tokenIndex < phonemePlan.tokens.size()) {
                const EnglishToken& boundaryToken =
                    phonemePlan.tokens[b.tokenIndex];
                if (boundaryToken.normalized == "..." ||
                    boundaryToken.original.find("...") != std::string::npos)
                    slot.ellipsis = true;
            }
        }
    }

    // Build phrase ranges per sentence.
    std::vector<ProsodyPhrase> phrases;
    std::vector<uint32_t> phraseOf(n, 0u);
    for (std::size_t s = 0; s <= maxSentence; ++s) {
        if (sentenceFirst[s] < 0) continue;
        const int first = sentenceFirst[s];
        const int last = sentenceLast[s];
        int phraseStart = first;
        for (int i = first; i <= last; ++i) {
            const bool sentenceEnd = (i == last);
            const bool cutHere = sentenceEnd ||
                (static_cast<std::size_t>(i + 1) < cutKindAfter.size() &&
                 boundaryPriority(cutKindAfter[i + 1]) >=
                     boundaryPriority(EnglishBoundaryKind::Comma));
            if (!cutHere) continue;
            ProsodyPhrase phrase;
            phrase.firstPhoneme = static_cast<uint32_t>(phraseStart);
            phrase.phonemeCount = static_cast<uint32_t>(i - phraseStart + 1);
            phrase.sentenceIndex = static_cast<uint32_t>(s);
            phrase.contour = sentenceEnd ? sentenceContour[s]
                                         : ProsodyContour::Continuation;
            phrase.sentenceEnd = sentenceEnd;
            const uint32_t index = static_cast<uint32_t>(phrases.size());
            for (int k = phraseStart; k <= i; ++k)
                phraseOf[static_cast<std::size_t>(k)] = index;
            phrases.push_back(phrase);
            phraseStart = i + 1;
        }
    }
    if (phrases.empty()) {
        if (error) *error = "prosody could not group sentences into phrases";
        return false;
    }

    // Phrase-final vowel and consonant maps.
    std::vector<int> phraseFinalVowel(phrases.size(), -1);
    std::vector<int> phraseFinalPhoneme(phrases.size(), -1);
    for (std::size_t pi = 0; pi < phrases.size(); ++pi) {
        const ProsodyPhrase& phrase = phrases[pi];
        const std::size_t end = phrase.firstPhoneme + phrase.phonemeCount;
        phraseFinalPhoneme[pi] = static_cast<int>(end - 1u);
        for (std::size_t i = end; i > phrase.firstPhoneme; --i) {
            if (englishPhonemeIsVowel(phonemePlan.phonemes[i - 1u])) {
                phraseFinalVowel[pi] = static_cast<int>(i - 1u);
                break;
            }
        }
    }

    // Durations and amplitudes.
    std::vector<double> durations(n, 0.0);
    std::vector<float> amplitudes(n, 1.0f);
    std::vector<float> durationScales(n, 1.0f);
    std::vector<float> prominence(n, 0.0f);
    std::vector<bool> voicedFlags(n, false);
    for (std::size_t i = 0; i < n; ++i) {
        const EnglishPhoneme ph = phonemePlan.phonemes[i];
        const FormantPhonemeParams& params = EnglishFormantTable::params(ph);
        const bool vowel = englishPhonemeIsVowel(ph);
        const PhonemeStress stress = effectiveStress[i];
        const uint32_t pi = phraseOf[i];
        double scale = 1.0 / effectiveRate;
        double stressFactor = 1.0;
        float stressAmp = 0.88f;
        float prom = 0.0f;
        if (vowel) {
            if (stress == PhonemeStress::Primary) {
                stressFactor = 1.28 * sp.stressDurationScale *
                               (1.0 + 0.08 * config.emphasis) *
                               expr.stressDurationScale;
                stressAmp = 1.18f * sp.stressIntensityScale *
                            expr.stressAmplitudeScale;
                prom = static_cast<float>(clampD(1.0 + 0.20 * config.emphasis,
                                                 0.0, 1.5));
            } else if (stress == PhonemeStress::Secondary) {
                stressFactor = 1.12 * sp.stressDurationScale *
                               expr.stressDurationScale;
                stressAmp = 1.09f * sp.stressIntensityScale *
                            expr.stressAmplitudeScale;
                prom = 0.55f;
            } else {
                const bool functionWord =
                    wordOf[i] < wordIsFunction.size() &&
                    wordIsFunction[wordOf[i]];
                stressFactor = functionWord ? 0.78 : 0.84;
                stressAmp = functionWord ? 0.82f : 0.86f;
            }
        } else {
            const bool voiced = englishPhonemeIsVoiced(ph) &&
                                params.voiced > 0.001f;
            stressFactor = voiced ? 1.06 : 0.95;
            stressAmp = 1.0f;
        }
        double finalFactor = 1.0;
        if (static_cast<int>(i) == phraseFinalVowel[pi]) {
            const bool sentenceFinal = phrases[pi].sentenceEnd;
            finalFactor *= (sentenceFinal ? 1.36 : 1.15) *
                           expr.finalLengtheningScale;
        }
        if (static_cast<int>(i) == phraseFinalPhoneme[pi] && !vowel)
            finalFactor *= (phrases[pi].sentenceEnd ? 1.12 : 1.08) *
                           expr.finalLengtheningScale;
        if (wordEnd[i] && vowel && static_cast<int>(i) != phraseFinalVowel[pi])
            finalFactor *= 1.03;
        const double baseDur = static_cast<double>(params.durationSeconds);
        double duration = baseDur * scale * stressFactor * finalFactor;
        duration = clampD(duration, 0.020, 0.600);
        durations[i] = duration;
        durationScales[i] = static_cast<float>(duration / std::max(baseDur, 1e-6));
        float amp = static_cast<float>(params.amplitude) * stressAmp *
                    sp.intensityScale * config.intensityScale *
                    expr.amplitudeScale;
        amp = clampF(amp, 0.0f, 1.5f);
        amplitudes[i] = amp;
        prominence[i] = prom;
        voicedFlags[i] = englishPhonemeIsVoiced(ph) && params.voiced > 0.001f;
    }

    // Timeline including pauses.
    std::vector<ProsodyPause> pauses;
    std::vector<double> starts(n, 0.0);
    std::vector<double> ends(n, 0.0);
    double t = 0.0;
    auto appendPause = [&](std::size_t index) {
        if (index >= pauseSpecs.size() || !pauseSpecs[index].active) return;
        const PauseSpec& spec = pauseSpecs[index];
        double seconds = spec.baseSeconds * sp.pauseScale *
                         config.pauseScale * expr.pauseScale / effectiveRate;
        if (config.expressive.inferFromPunctuation && cues.ellipsis &&
            spec.ellipsis)
            seconds *= 1.45;
        seconds = clampD(seconds, 0.015, 1.5);
        ProsodyPause pause;
        pause.afterPhonemeIndex = static_cast<uint32_t>(index);
        pause.startSeconds = t;
        pause.durationSeconds = seconds;
        pause.kind = spec.kind;
        pause.sentenceEnd = spec.sentenceEnd;
        pauses.push_back(pause);
        t += seconds;
    };
    appendPause(0u);
    for (std::size_t i = 0; i < n; ++i) {
        starts[i] = t;
        t += durations[i];
        ends[i] = t;
        appendPause(i + 1u);
    }
    const double totalDuration = t;

    // Fill syllable times and phrase ranges/times.
    for (SyllableInfo& syllable : syllables) {
        const std::size_t first = syllable.firstPhoneme;
        const std::size_t last =
            std::min<std::size_t>(n, first + syllable.phonemeCount);
        if (first < n && last > first) {
            syllable.startSeconds = starts[first];
            syllable.endSeconds = ends[last - 1u];
        }
    }
    for (std::size_t pi = 0; pi < phrases.size(); ++pi) {
        ProsodyPhrase& phrase = phrases[pi];
        const std::size_t first = phrase.firstPhoneme;
        const std::size_t last = first + phrase.phonemeCount - 1u;
        phrase.startSeconds = starts[first];
        phrase.durationSeconds = ends[last] - starts[first];
        phrase.pitchRangeSemitones = static_cast<float>(effectiveRange);
    }

    // Pitch contours per phrase: continuous function of time with Gaussian
    // stress accents and terminal boundary ramp.
    out.phonemes.resize(n);
    for (std::size_t pi = 0; pi < phrases.size(); ++pi) {
        const ProsodyPhrase& phrase = phrases[pi];
        const std::size_t first = phrase.firstPhoneme;
        const std::size_t endIdx = first + phrase.phonemeCount;
        const double phraseStart = phrase.startSeconds;
        const double phraseEnd = phrase.startSeconds + phrase.durationSeconds;
        const double phraseDur = std::max(phrase.durationSeconds, 0.001);

        std::vector<AccentBump> accents;
        for (std::size_t si = 0; si < syllables.size(); ++si) {
            const SyllableInfo& syllable = syllables[si];
            if (syllable.firstPhoneme < first ||
                syllable.firstPhoneme + syllable.phonemeCount > endIdx)
                continue;
            if (syllable.stress == PhonemeStress::None) continue;
            const std::size_t v = syllable.vowelPhoneme;
            if (v >= n) continue;
            const double center = (starts[v] + ends[v]) * 0.5;
            const double syllableDur = std::max(0.001, syllable.endSeconds -
                                                       syllable.startSeconds);
            AccentBump bump;
            bump.center = center;
            bump.sigma = std::max(0.040, syllableDur * 0.65);
            const double baseHeight =
                syllable.stress == PhonemeStress::Primary ? 0.34 : 0.16;
            bump.height = baseHeight * effectiveRange * sp.stressPitchScale *
                          (1.0 + 0.25 * config.emphasis) *
                          expr.stressPitchScale * expr.pitchDynamicsScale;
            accents.push_back(bump);
        }
        // Wh-question onset prominence on the first stressed syllable (or
        // first vowel) of the sentence.
        if (phrase.contour == ProsodyContour::WhQuestion) {
            for (std::size_t i = first; i < endIdx; ++i) {
                if (!englishPhonemeIsVowel(phonemePlan.phonemes[i])) continue;
                AccentBump bump;
                bump.center = (starts[i] + ends[i]) * 0.5;
                bump.sigma = 0.060;
                bump.height = 0.18 * effectiveRange * sp.stressPitchScale *
                              expr.stressPitchScale * expr.pitchDynamicsScale;
                accents.push_back(bump);
                break;
            }
        }
        // Terminal boundary ramp starts at last syllable onset.
        double terminalStart = phraseEnd - 0.08;
        if (!syllables.empty()) {
            int best = -1;
            for (std::size_t si = 0; si < syllables.size(); ++si) {
                const SyllableInfo& s = syllables[si];
                if (s.firstPhoneme >= first &&
                    s.firstPhoneme + s.phonemeCount <= endIdx) {
                    if (best < 0 ||
                        s.firstPhoneme > syllables[static_cast<std::size_t>(best)].firstPhoneme)
                        best = static_cast<int>(si);
                }
            }
            if (best >= 0)
                terminalStart = syllables[static_cast<std::size_t>(best)].startSeconds;
        }
        terminalStart = clampD(terminalStart, phraseStart, phraseEnd - 0.001);
        double terminalHeight = 0.0;
        switch (phrase.contour) {
            case ProsodyContour::Statement:
                terminalHeight = -0.14 * effectiveRange * sp.terminalScale;
                break;
            case ProsodyContour::YesNoQuestion:
                terminalHeight = 0.42 * effectiveRange * sp.terminalScale *
                                 sp.continuationRiseScale;
                break;
            case ProsodyContour::WhQuestion:
                terminalHeight = -0.20 * effectiveRange * sp.terminalScale;
                break;
            case ProsodyContour::Exclamation:
                terminalHeight = -0.12 * effectiveRange * sp.terminalScale;
                break;
            case ProsodyContour::Continuation:
                terminalHeight = 0.12 * effectiveRange * sp.terminalScale *
                                 sp.continuationRiseScale;
                break;
            default:
                break;
        }
        terminalHeight *= static_cast<double>(expr.finalPitchScale);
        const double declination = 0.18 * effectiveRange *
                                   sp.declinationScale *
                                   static_cast<double>(expr.pitchDynamicsScale);
        ProsodyPhrase& mutablePhrase = phrases[pi];
        mutablePhrase.declinationSemitones = static_cast<float>(declination);
        auto pitchAt = [&](double time) {
            const double u = clampD((time - phraseStart) / phraseDur, 0.0, 1.0);
            double semis = expr.pitchBaselineSemitones +
                           sp.pitchOffsetRange * effectiveRange +
                           (0.5 - u) * declination;
            for (const AccentBump& bump : accents) {
                const double d = (time - bump.center) / bump.sigma;
                semis += bump.height * std::exp(-0.5 * d * d);
            }
            if (time > terminalStart) {
                const double ramp = smoothstep((time - terminalStart) /
                                               std::max(0.001, phraseEnd - terminalStart));
                semis += terminalHeight * ramp;
            }
            if (phrase.contour == ProsodyContour::Exclamation) {
                const double u2 = clampD((time - phraseStart) / phraseDur, 0.0, 1.0);
                semis += 0.06 * effectiveRange * (1.0 - u2);
            }
            return static_cast<float>(std::clamp(semis, -24.0, 24.0));
        };
        for (std::size_t i = first; i < endIdx; ++i) {
            ProsodyPhoneme& p = out.phonemes[i];
            p.phonemeIndex = static_cast<uint32_t>(i);
            p.symbolId = static_cast<uint16_t>(phonemePlan.phonemes[i]);
            p.stress = effectiveStress[i];
            p.syllableIndex = syllableOf[i];
            p.wordIndex = wordOf[i];
            p.phraseIndex = static_cast<uint32_t>(pi);
            p.startSeconds = starts[i];
            p.durationSeconds = durations[i];
            p.durationScale = durationScales[i];
            p.stressProminence = prominence[i];
            p.amplitude = amplitudes[i];
            p.voiced = voicedFlags[i];
            p.wordStart = wordStart[i];
            p.wordEnd = wordEnd[i];
            p.phraseEnd = (i + 1u == endIdx);
            p.sentenceEnd = p.phraseEnd && phrase.sentenceEnd;
            if (p.voiced) {
                p.pitchStartSemitones = pitchAt(starts[i]);
                p.pitchEndSemitones = pitchAt(ends[i]);
            } else {
                p.pitchStartSemitones = 0.0f;
                p.pitchEndSemitones = 0.0f;
            }
        }
    }
    out.sampleRate = 48000;
    out.config = config;
    out.expressive = expr;
    out.cues = cues;
    out.cuesApplied = expressiveDiag.cuesApplied;
    out.pauses = std::move(pauses);
    out.phrases = std::move(phrases);
    out.totalDurationSeconds = totalDuration;
    out.totalFrames = static_cast<uint64_t>(
        std::llround(totalDuration * static_cast<double>(out.sampleRate)));
    if (!out.valid()) {
        if (error) *error = "prosody engine produced invalid plan";
        return false;
    }
    return true;
}

bool ProsodyEngine::applyToFormantPlan(const ProsodyPlan& prosody,
                                        const EnglishPronunciationPlan& phonemePlan,
                                        const FormantVoice& inputVoice,
                                        const FormantSynthConfig& inputConfig,
                                        FormantSynthesisPlan& out,
                                        std::string* error) {
    out = FormantSynthesisPlan{};
    FormantSynthConfig config = inputConfig;
    if (!config.valid(error)) return false;
    FormantVoice voice = inputVoice;
    voice.sanitize();
    if (!prosody.valid() || prosody.phonemes.size() != phonemePlan.phonemes.size()) {
        if (error) *error = "invalid prosody plan or phoneme count mismatch";
        return false;
    }
    const double sampleRate = static_cast<double>(config.sampleRate);
    auto framesFor = [&](double seconds) {
        return std::max<uint32_t>(
            1u, static_cast<uint32_t>(
                    std::min<uint64_t>(0xFFFFFFFFu,
                        static_cast<uint64_t>(std::llround(std::max(0.001, seconds) *
                                                           sampleRate)))));
    };
    const uint32_t leadFrames = framesFor(0.015);
    FormantSegment lead = makeSilenceSegment(0.015, config.sampleRate, false);
    lead.frameCount = leadFrames;
    out.segments.push_back(lead);
    std::size_t pauseCursor = 0u;
    auto appendPauses = [&](std::size_t afterIndex) {
        while (pauseCursor < prosody.pauses.size() &&
               prosody.pauses[pauseCursor].afterPhonemeIndex == afterIndex) {
            const ProsodyPause& pause = prosody.pauses[pauseCursor];
            FormantSegment seg = makeSilenceSegment(
                pause.durationSeconds, config.sampleRate, pause.sentenceEnd);
            out.segments.push_back(seg);
            ++pauseCursor;
        }
    };
    appendPauses(0u);
    for (std::size_t i = 0; i < prosody.phonemes.size(); ++i) {
        const ProsodyPhoneme& p = prosody.phonemes[i];
        const EnglishPhoneme ph = phonemePlan.phonemes[i];
        FormantSegment seg;
        seg.symbolId = static_cast<uint16_t>(ph);
        seg.frameCount = framesFor(p.durationSeconds);
        seg.target = EnglishFormantTable::params(ph);
        const bool voiced = p.voiced && seg.target.voiced > 0.001f;
        seg.pitchStartSemitones = voiced ? p.pitchStartSemitones : 0.0f;
        seg.pitchEndSemitones = voiced ? p.pitchEndSemitones : 0.0f;
        seg.amplitude = p.amplitude;
        seg.isSilence = false;
        seg.wordStart = p.wordStart;
        seg.sentenceEnd = p.sentenceEnd;
        seg.stress = p.stress == PhonemeStress::Primary ? 1.0f
                    : p.stress == PhonemeStress::Secondary ? 0.5f : 0.0f;
        out.segments.push_back(seg);
        appendPauses(i + 1u);
    }
    FormantSegment tail = makeSilenceSegment(0.025, config.sampleRate, false);
    out.segments.push_back(tail);
    uint64_t cursor = 0u;
    for (FormantSegment& seg : out.segments) {
        seg.startFrame = cursor;
        cursor += seg.frameCount;
    }
    out.sampleRate = config.sampleRate;
    out.totalFrames = cursor;
    std::ostringstream seedText;
    seedText << phonemePlan.spokenText << '|' << prosodyStyleKey(prosody.config.style)
             << '|' << prosody.config.speakingRate << '|'
             << prosody.config.pitchRangeScale << '|'
             << prosody.config.intensityScale << '|'
             << voice.baseF0Hz << '|' << config.sampleRate;
    if (!prosody.config.expressive.isNeutral()) {
        seedText << "|expr|" << static_cast<int>(prosody.config.expressive.emotion)
                 << '|' << static_cast<int>(prosody.config.expressive.style)
                 << '|' << prosody.config.expressive.emotionStrength
                 << '|' << prosody.config.expressive.styleStrength
                 << '|' << (prosody.config.expressive.inferFromPunctuation ? 1 : 0);
    }
    out.seed = fnv1a(seedText.str());
    if (out.seed == 0u) out.seed = 1u;
    if (!out.valid()) {
        if (error) *error = "prosody bridge produced invalid synthesis plan";
        return false;
    }
    VocalTractModel::apply(out);
    CoarticulationModel::apply(out);
    ExpressiveDeliveryModel::applyToPlan(out, prosody.expressive);
    if (!out.valid()) {
        if (error) *error = "prosody bridge produced invalid synthesis plan";
        return false;
    }
    return true;
}

bool ProsodyEngine::buildSynthesisPlan(const EnglishPronunciationPlan& phonemePlan,
                                       const FormantVoice& voice,
                                       const FormantSynthConfig& synthConfig,
                                       const ProsodyConfig& config,
                                       FormantSynthesisPlan& out,
                                       std::string* error) {
    ProsodyPlan prosody;
    if (!build(phonemePlan, voice, config, prosody, error)) return false;
    return applyToFormantPlan(prosody, phonemePlan, voice, synthConfig, out, error);
}

std::string ProsodyEngine::describePlan(const ProsodyPlan& plan) {
    std::ostringstream os;
    os << "style=" << prosodyStyleKey(plan.config.style)
       << " rate=" << plan.config.speakingRate
       << " emphasis=" << plan.config.emphasis
       << " duration=" << plan.totalDurationSeconds << "s"
       << " frames=" << plan.totalFrames
       << " phonemes=" << plan.phonemes.size()
       << " pauses=" << plan.pauses.size()
       << " phrases=" << plan.phrases.size() << "\n";
    for (const ProsodyPhrase& phrase : plan.phrases) {
        os << "  phrase " << phrase.firstPhoneme << "+" << phrase.phonemeCount
           << " contour=" << prosodyContourKey(phrase.contour)
           << " start=" << phrase.startSeconds
           << " dur=" << phrase.durationSeconds
           << " range=" << phrase.pitchRangeSemitones
           << " decl=" << phrase.declinationSemitones << "\n";
    }
    for (const ProsodyPause& pause : plan.pauses) {
        os << "  pause after=" << pause.afterPhonemeIndex
           << " t=" << pause.startSeconds
           << " dur=" << pause.durationSeconds
           << " kind=" << englishBoundaryKindKey(pause.kind) << "\n";
    }
    if (!plan.phonemes.empty()) {
        os << "  firstPitch=" << plan.phonemes.front().pitchStartSemitones
           << " lastPitch=" << plan.phonemes.back().pitchEndSemitones << "\n";
    }
    return os.str();
}
