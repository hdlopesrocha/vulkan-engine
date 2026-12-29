#include "src/core/voice/coarticulation/CoarticulationModel.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/core/voice/formant/EnglishFormantTable.hpp"
#include "src/core/voice/phoneme/EnglishPhoneme.hpp"
#include "src/core/voice/phoneme/EnglishPhonemeTraits.hpp"

namespace {

float clampF(float v, float lo, float hi) {
    if (!std::isfinite(v)) return lo;
    return std::clamp(v, lo, hi);
}

bool validSymbol(const FormantSegment& seg, EnglishPhoneme& out) {
    if (seg.isSilence) return false;
    const auto id = static_cast<EnglishPhoneme>(seg.symbolId);
    if (!englishPhonemeIsValid(id)) return false;
    out = id;
    return true;
}

void clampFormants(FormantPhonemeParams& p, const FormantPhonemeParams& base) {
    p.f1 = clampF(p.f1, std::max(120.0f, base.f1 * 0.88f),
                  base.f1 * 1.12f);
    p.f2 = clampF(p.f2, std::max(250.0f, base.f2 * 0.76f),
                  base.f2 * 1.24f);
    p.f3 = clampF(p.f3, std::max(500.0f, base.f3 * 0.84f),
                  base.f3 * 1.16f);
    p.f4 = std::max(p.f4, p.f3 + 100.0f);
    p.f2 = std::max(p.f2, p.f1 + 80.0f);
    p.f3 = std::max(p.f3, p.f2 + 120.0f);
    if (base.f1End > 0.0f && base.f2End > 0.0f && base.f3End > 0.0f) {
        p.f1End = clampF(p.f1End, std::max(120.0f, base.f1End * 0.86f),
                         base.f1End * 1.14f);
        p.f2End = clampF(p.f2End, std::max(250.0f, base.f2End * 0.74f),
                         base.f2End * 1.26f);
        p.f3End = clampF(p.f3End, std::max(500.0f, base.f3End * 0.82f),
                         base.f3End * 1.18f);
        p.f2End = std::max(p.f2End, p.f1End + 80.0f);
        p.f3End = std::max(p.f3End, p.f2End + 100.0f);
    }
}

}  // namespace

void CoarticulationModel::apply(FormantSynthesisPlan& plan,
                                const CoarticulationConfig& inputConfig,
                                CoarticulationDiagnostics* diagnostics) {
    if (diagnostics) *diagnostics = CoarticulationDiagnostics{};
    if (!plan.valid()) return;
    CoarticulationConfig config = inputConfig;
    if (!config.valid()) config.sanitize();
    config.sanitize();
    if (!config.enabled) return;

    const std::size_t n = plan.segments.size();
    std::vector<FormantPhonemeParams> base(n);
    for (std::size_t i = 0; i < n; ++i) base[i] = plan.segments[i].target;
    std::vector<EnglishPhoneme> phonemes(n, EnglishPhoneme::AA);
    std::vector<bool> valid(n, false);
    for (std::size_t i = 0; i < n; ++i)
        valid[i] = validSymbol(plan.segments[i], phonemes[i]);

    CoarticulationDiagnostics local;
    double shiftSum = 0.0;
    uint32_t shiftCount = 0;

    for (std::size_t i = 0; i < n; ++i) {
        FormantSegment& seg = plan.segments[i];
        if (!valid[i]) {
            seg.formantTransitionScale = 1.0f;
            seg.noiseTransitionScale = 1.0f;
            continue;
        }
        ++local.segmentsVisited;
        const EnglishPhoneme ph = phonemes[i];
        const EnglishPhonemeFeatures f = EnglishPhonemeTraits::features(ph);
        FormantPhonemeParams p = base[i];
        const FormantPhonemeParams original = p;
        const double durationSeconds = plan.sampleRate > 0
            ? static_cast<double>(seg.frameCount) /
                  static_cast<double>(plan.sampleRate)
            : 0.08;
        const double durationFactor =
            std::clamp(durationSeconds / 0.085, 0.65, 1.45);
        const double stressFactor =
            1.0 + 0.06 * static_cast<double>(seg.stress);

        // Transition time scales: short/crisp for obstruents, smoother for
        // vowels/glides; linked to duration and stress.
        float formantScale = 1.0f;
        float noiseScale = 1.0f;
        switch (f.manner) {
            case PhonemeManner::Vowel:
                formantScale = config.vowelTransitionScale * 1.05f;
                noiseScale = 1.0f;
                break;
            case PhonemeManner::Plosive:
                formantScale = config.obstruentFormantScale * 0.90f;
                noiseScale = config.obstruentNoiseScale * 0.85f;
                break;
            case PhonemeManner::Affricate:
                formantScale = config.obstruentFormantScale;
                noiseScale = config.obstruentNoiseScale;
                break;
            case PhonemeManner::Fricative:
                formantScale = config.obstruentFormantScale * 1.10f;
                noiseScale = config.obstruentNoiseScale;
                break;
            case PhonemeManner::Nasal:
                formantScale = 1.0f;
                noiseScale = 0.9f;
                break;
            case PhonemeManner::Liquid:
                formantScale = 1.06f;
                noiseScale = 0.9f;
                break;
            case PhonemeManner::Glide:
                formantScale = 1.12f;
                noiseScale = 0.9f;
                break;
            default:
                break;
        }
        seg.formantTransitionScale = static_cast<float>(std::clamp(
            static_cast<double>(formantScale) * durationFactor * stressFactor,
            0.35, 1.9));
        seg.noiseTransitionScale = static_cast<float>(std::clamp(
            static_cast<double>(noiseScale) * durationFactor, 0.25, 1.5));

        // Locate adjacent non-silence context within bounded lookahead.
        int prevIndex = -1;
        int nextIndex = -1;
        if (i > 0u && valid[i - 1u]) prevIndex = static_cast<int>(i - 1u);
        if (nextIndex < 0 && i + 1u < n) {
            if (valid[i + 1u]) {
                nextIndex = static_cast<int>(i + 1u);
            } else if (plan.segments[i + 1u].isSilence) {
                ++local.boundariesSkipped;
            }
        }
        // Additional (bounded) anticipatory lookahead over up to N phonemes.
        std::vector<std::pair<int, float>> future;
        if (config.lookaheadPhonemes > 1u) {
            float decay = 0.55f;
            for (uint32_t k = 2u; k <= config.lookaheadPhonemes; ++k) {
                const std::size_t idx = i + k;
                if (idx >= n) break;
                if (!valid[idx]) break;
                future.emplace_back(static_cast<int>(idx), decay);
                decay *= 0.55f;
            }
        }
        const float prevBoundary =
            (prevIndex >= 0 && seg.wordStart)
                ? config.wordBoundaryScale : 1.0f;
        const float nextBoundary =
            (nextIndex >= 0 && plan.segments[static_cast<std::size_t>(nextIndex)].wordStart)
                ? config.wordBoundaryScale : 1.0f;

        if (f.vowel) {
            // Formant locus blending from adjacent context.
            const double baseF1 = base[i].f1;
            const double baseF2 = base[i].f2;
            const double baseF3 = base[i].f3;
            const bool diphthong =
                base[i].f1End > 0.0f && base[i].f2End > 0.0f &&
                base[i].f3End > 0.0f;
            const double baseF1End = base[i].f1End;
            const double baseF2End = base[i].f2End;
            const double baseF3End = base[i].f3End;
            bool changed = false;
            float nasalAccum = 0.0f;
            auto applyVowelInfluence = [&](int neighborIndex, float weight,
                                           bool applyToStart, bool applyToEnd) {
                if (neighborIndex < 0 || weight <= 0.0f) return;
                const std::size_t ni = static_cast<std::size_t>(neighborIndex);
                if (!valid[ni]) return;
                const EnglishPhoneme nph = phonemes[ni];
                const EnglishPhonemeFeatures nf =
                    EnglishPhonemeTraits::features(nph);
                const FormantPhonemeParams& np = base[ni];
                float locusF1 = np.f1;
                float locusF2 = np.f2;
                float locusF3 = np.f3;
                if (nf.vowel && base[ni].f1End > 0.0f &&
                    base[ni].f2End > 0.0f && base[ni].f3End > 0.0f) {
                    locusF1 = 0.5f * (np.f1 + base[ni].f1End);
                    locusF2 = 0.5f * (np.f2 + base[ni].f2End);
                    locusF3 = 0.5f * (np.f3 + base[ni].f3End);
                }
                // Front/back/rounded/labial place weighting from features.
                float placeWeight = 1.0f;
                if (nf.consonant) {
                    if (nf.labial || nf.rounded) placeWeight = 1.05f;
                    else if (nf.coronal) placeWeight = 0.95f;
                    else if (nf.dorsal) placeWeight = 1.0f;
                }
                const float w = weight * placeWeight;
                if (applyToStart) {
                    p.f1 += static_cast<float>(w * 0.30 *
                                               (locusF1 - baseF1));
                    p.f2 += static_cast<float>(w * (locusF2 - baseF2));
                    p.f3 += static_cast<float>(w * (locusF3 - baseF3));
                    changed = changed || std::abs(w) > 1e-4f;
                }
                if (diphthong && applyToEnd) {
                    p.f1End += static_cast<float>(w * 0.25 *
                                                  (locusF1 - baseF1End));
                    p.f2End += static_cast<float>(w * (locusF2 - baseF2End));
                    p.f3End += static_cast<float>(w * (locusF3 - baseF3End));
                }
                if (nf.nasal)
                    nasalAccum = std::max(
                        nasalAccum,
                        config.nasalSpreadStrength * std::abs(weight) / 0.4f);
                if (nf.rounded && nf.vowel && !f.rounded) {
                    // Lip rounding carryover slightly lowers upper formants.
                    const float roundPull = 0.06f * std::abs(weight);
                    if (applyToStart) {
                        p.f2 *= 1.0f - roundPull;
                        p.f3 *= 1.0f - roundPull * 0.6f;
                    }
                }
            };
            if (prevIndex >= 0) {
                const bool prevVowel =
                    valid[static_cast<std::size_t>(prevIndex)] &&
                    EnglishPhonemeTraits::features(
                        phonemes[static_cast<std::size_t>(prevIndex)]).vowel;
                const float w = (prevVowel ? config.vowelToVowelStrength
                                           : config.carryoverStrength) *
                                prevBoundary;
                applyVowelInfluence(prevIndex, w, true, false);
            }
            if (nextIndex >= 0) {
                const bool nextVowel =
                    valid[static_cast<std::size_t>(nextIndex)] &&
                    EnglishPhonemeTraits::features(
                        phonemes[static_cast<std::size_t>(nextIndex)]).vowel;
                const float w =
                    (nextVowel ? config.vowelToVowelStrength
                               : config.anticipatoryStrength) *
                    nextBoundary;
                applyVowelInfluence(nextIndex, w, !diphthong, true);
            }
            for (const auto& [idx, decay] : future) {
                const bool nv = EnglishPhonemeTraits::features(phonemes[idx]).vowel;
                const float w =
                    (nv ? config.vowelToVowelStrength
                        : config.anticipatoryStrength) * decay *
                    nextBoundary * 0.5f;
                applyVowelInfluence(idx, w, !diphthong, true);
            }
            if (nasalAccum > 0.0f) {
                p.nasal = clampF(p.nasal + nasalAccum, 0.0f, 0.55f);
                ++local.nasalTransitions;
            }
            clampFormants(p, base[i]);
            if (changed) {
                ++local.vowelTransitions;
                if (diphthong) ++local.diphthongTransitions;
            }
        } else {
            // Consonant targets: gently approach adjacent vowel formants while
            // preserving closure/burst/noise/voicing definitions.
            bool changed = false;
            auto pullConsonant = [&](int neighborIndex, float weight,
                                     bool alsoBurstShape) {
                if (neighborIndex < 0 || weight <= 0.0f) return;
                const std::size_t ni = static_cast<std::size_t>(neighborIndex);
                if (!valid[ni]) return;
                if (!EnglishPhonemeTraits::features(phonemes[ni]).vowel) return;
                const FormantPhonemeParams& vp = base[ni];
                const float w = weight * config.consonantAdjustStrength;
                p.f2 += w * (vp.f2 - base[i].f2);
                p.f3 += w * (vp.f3 - base[i].f3);
                p.f1 += w * 0.20f * (vp.f1 - base[i].f1);
                if (alsoBurstShape) {
                    const EnglishPhonemeFeatures vf =
                        EnglishPhonemeTraits::features(phonemes[ni]);
                    if (vf.rounded) {
                        p.noiseCenter *= 1.0f - 0.06f * w;
                    } else if (vf.front) {
                        p.noiseCenter *= 1.0f + 0.03f * w;
                    }
                    p.noiseCenter = clampF(
                        p.noiseCenter, base[i].noiseCenter * 0.86f,
                        base[i].noiseCenter * 1.14f);
                }
                changed = changed || w > 1e-4f;
            };
            if (prevIndex >= 0)
                pullConsonant(prevIndex, prevBoundary, false);
            if (nextIndex >= 0) {
                const bool isObstruent =
                    f.manner == PhonemeManner::Plosive ||
                    f.manner == PhonemeManner::Affricate ||
                    f.manner == PhonemeManner::Fricative;
                pullConsonant(nextIndex, nextBoundary, isObstruent);
            }
            for (const auto& [idx, decay] : future) {
                if (nextIndex >= 0) break;
                pullConsonant(idx, decay * nextBoundary * 0.5f, false);
            }
            clampFormants(p, base[i]);
            // Hard-preserve stop/affricate closure and burst landmarks.
            p.closure = base[i].closure;
            p.burst = base[i].burst;
            p.voiced = base[i].voiced;
            p.noise = base[i].noise;
            if (changed) ++local.consonantTransitions;
        }
        if (!std::isfinite(p.f1) || !std::isfinite(p.f2) ||
            !std::isfinite(p.f3) || !std::isfinite(p.f4)) {
            p = base[i];
        }
        // Clamp nasal spread; do not alter consonant manner constants.
        if (!f.vowel) {
            p.nasal = base[i].nasal;
        }
        seg.target = p;
        const float shift = std::max(
            std::max(std::abs(p.f1 - original.f1),
                     std::abs(p.f2 - original.f2)),
            std::abs(p.f3 - original.f3));
        if (shift > 0.5f) {
            ++local.transitionsApplied;
            local.maxFormantShiftHz =
                std::max(local.maxFormantShiftHz, shift);
            shiftSum += shift;
            ++shiftCount;
        }
    }
    local.meanAbsFormantShiftHz = shiftCount > 0u
        ? static_cast<float>(shiftSum / shiftCount) : 0.0f;
    if (diagnostics) *diagnostics = local;
}
