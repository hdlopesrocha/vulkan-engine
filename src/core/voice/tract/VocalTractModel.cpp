#include "src/core/voice/tract/VocalTractModel.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "src/core/voice/phoneme/EnglishPhoneme.hpp"
#include "src/core/voice/phoneme/EnglishPhonemeTraits.hpp"
#include "src/core/voice/tract/ArticulatoryTable.hpp"

namespace {

float clampF(float v, float lo, float hi, float fallback = 0.0f) {
    if (!std::isfinite(v)) return fallback;
    return std::clamp(v, lo, hi);
}

float mix(float a, float b, float t) {
    return a + (b - a) * t;
}

// Piecewise log-frequency noise-center anchor mapping from constriction
// location. 0 glottal, .25 velar, .45 postalveolar/palatal, .60 alveolar,
// .75 dental, .88 labiodental, 1.0 bilabial.
float placeNoiseCenter(float location, float sibilance) {
    struct Anchor { float loc; float hz; };
    static const Anchor kAnchors[] = {
        {0.00f, 1500.0f}, {0.25f, 1900.0f}, {0.45f, 2900.0f},
        {0.60f, 3200.0f}, {0.75f, 3000.0f}, {0.88f, 2200.0f},
        {1.00f, 1000.0f}};
    const float loc = clampF(location, 0.0f, 1.0f, 0.5f);
    float hz = 1900.0f;
    for (std::size_t i = 0; i + 1u < sizeof(kAnchors) / sizeof(kAnchors[0]);
         ++i) {
        if (loc >= kAnchors[i].loc && loc <= kAnchors[i + 1u].loc) {
            const float span = std::max(1e-5f, kAnchors[i + 1u].loc -
                                                  kAnchors[i].loc);
            const float u = (loc - kAnchors[i].loc) / span;
            hz = std::exp(mix(std::log(kAnchors[i].hz),
                              std::log(kAnchors[i + 1u].hz), u));
            break;
        }
    }
    // Sibilants at the alveolar/postalveolar region raise the noise peak.
    if (sibilance > 0.5f && loc >= 0.40f && loc <= 0.70f) {
        const float target = loc < 0.53f ? 2900.0f : 4800.0f;
        hz = mix(hz, target, clampF((sibilance - 0.5f) * 2.0f, 0.0f, 1.0f));
    }
    return clampF(hz, 400.0f, 9000.0f, 1900.0f);
}

void adjustFormants(FormantPhonemeParams& p, const ArticulatoryTarget& t,
                    const VocalTractConfig& cfg, float* maxShift) {
    const float tongue = clampF(cfg.tongueCoupling, 0.0f, 1.5f, 1.0f);
    const float lips =
        clampF(cfg.lipRoundingCoupling, 0.0f, 1.5f, 1.0f);
    const float bandwidth =
        clampF(cfg.bandwidthCoupling, 0.0f, 1.5f, 1.0f);
    const float f1Before = p.f1, f2Before = p.f2, f3Before = p.f3;
    p.f1 *= 1.0f + tongue *
        (0.08f * (0.55f - t.jawOpen) + 0.05f * (0.55f - t.tongueHeight));
    p.f2 *= 1.0f + tongue * (0.06f * (0.5f - t.tongueBackness)) -
            lips * (0.07f * t.lipRounding + 0.03f * t.lipProtrusion);
    p.f3 *= 1.0f - tongue * 0.10f * t.rhotic -
            lips * (0.025f * t.lipRounding + 0.02f * t.lipProtrusion);
    p.f4 *= 1.0f - lips * 0.02f * t.lipRounding + 0.03f * t.velum;
    p.f1 = clampF(p.f1, 120.0f, 1200.0f, f1Before);
    p.f2 = clampF(p.f2, 350.0f, 3400.0f, f2Before);
    p.f3 = clampF(p.f3, 900.0f, 4800.0f, f3Before);
    p.f4 = clampF(p.f4, 1800.0f, 6500.0f, 3500.0f);
    p.f2 = std::max(p.f2, p.f1 + 80.0f);
    p.f3 = std::max(p.f3, p.f2 + 120.0f);
    p.f4 = std::max(p.f4, p.f3 + 150.0f);
    if (maxShift) {
        *maxShift = std::max(*maxShift, std::abs(p.f1 - f1Before));
        *maxShift = std::max(*maxShift, std::abs(p.f2 - f2Before));
        *maxShift = std::max(*maxShift, std::abs(p.f3 - f3Before));
    }
    if (bandwidth > 0.0f) {
        p.bw1 = clampF(p.bw1 * (1.0f + bandwidth *
                        (0.25f * t.jawOpen + 0.15f * t.velum)),
                       40.0f, 900.0f, 80.0f);
        p.bw2 = clampF(p.bw2 * (1.0f + bandwidth *
                        (0.15f * t.lipRounding + 0.12f * t.velum +
                         0.05f * (1.0f - t.tongueHeight))),
                       40.0f, 1100.0f, 100.0f);
        p.bw3 = clampF(p.bw3 * (1.0f + bandwidth *
                        (0.12f * t.velum + 0.08f * t.rhotic +
                         0.05f * t.lipRounding)),
                       50.0f, 1400.0f, 140.0f);
        p.bw4 = clampF(p.bw4 * (1.0f + bandwidth * 0.10f * t.velum),
                       60.0f, 1800.0f, 200.0f);
    }
}

}  // namespace

FormantPhonemeParams VocalTractModel::acousticParamsFor(
    const ArticulatoryTarget& inputTarget,
    const FormantPhonemeParams& baseline,
    const VocalTractConfig& inputConfig,
    const ArticulatoryTarget* diphthongEnd) {
    ArticulatoryTarget target = inputTarget;
    target.sanitize();
    VocalTractConfig config = inputConfig;
    if (!config.valid()) config.sanitize();
    config.sanitize();
    if (!config.enabled) return baseline;
    FormantPhonemeParams p = baseline;
    float maxShift = 0.0f;
    adjustFormants(p, target, config, &maxShift);
    if (diphthongEnd && baseline.f1End > 0.0f && baseline.f2End > 0.0f &&
        baseline.f3End > 0.0f) {
        ArticulatoryTarget end = *diphthongEnd;
        end.sanitize();
        FormantPhonemeParams endP = baseline;
        endP.f1 = baseline.f1End;
        endP.f2 = baseline.f2End;
        endP.f3 = baseline.f3End;
        endP.f4 = baseline.f3End + 500.0f;
        adjustFormants(endP, end, config, &maxShift);
        p.f1End = endP.f1;
        p.f2End = endP.f2;
        p.f3End = endP.f3;
        p.f2End = std::max(p.f2End, p.f1End + 80.0f);
        p.f3End = std::max(p.f3End, p.f2End + 100.0f);
    } else if (baseline.f1End > 0.0f && baseline.f2End > 0.0f &&
               baseline.f3End > 0.0f) {
        p.f1End = baseline.f1End;
        p.f2End = baseline.f2End;
        p.f3End = baseline.f3End;
    } else {
        p.f1End = 0.0f;
        p.f2End = 0.0f;
        p.f3End = 0.0f;
    }
    // Nasal coupling from velum opening.
    p.nasal = clampF(target.velum *
                     clampF(config.nasalCoupling, 0.0f, 1.5f, 1.0f),
                     0.0f, 1.0f, baseline.nasal);
    // Noise spectral shaping from constriction place/degree/sibilance/lips.
    const float mappedCenter =
        placeNoiseCenter(target.constrictionLocation, target.sibilance) *
        (1.0f - 0.10f * target.lipRounding *
                       clampF(config.lipRoundingCoupling, 0.0f, 1.5f, 1.0f));
    const float centerMix = clampF(config.noiseCenterCoupling / 1.5f,
                                   0.0f, 1.0f, 0.67f);
    p.noiseCenter = clampF(
        mix(baseline.noiseCenter, mappedCenter, centerMix), 150.0f, 9500.0f,
        baseline.noiseCenter);
    const float mappedBw = 800.0f + 900.0f * target.sibilance +
                           600.0f * (1.0f - target.constrictionDegree);
    p.noiseBandwidth = clampF(0.5f * baseline.noiseBandwidth +
                                  0.5f * mappedBw,
                              200.0f, 5000.0f, baseline.noiseBandwidth);
    // Preserve source/timing definitions explicitly.
    p.closure = baseline.closure;
    p.burst = baseline.burst;
    p.voiced = baseline.voiced;
    p.noise = baseline.noise;
    p.amplitude = baseline.amplitude;
    p.durationSeconds = baseline.durationSeconds;
    return p;
}

void VocalTractModel::apply(FormantSynthesisPlan& plan,
                            const VocalTractConfig& inputConfig,
                            VocalTractDiagnostics* diagnostics) {
    if (diagnostics) *diagnostics = VocalTractDiagnostics{};
    if (!plan.valid()) return;
    VocalTractConfig config = inputConfig;
    if (!config.valid()) config.sanitize();
    config.sanitize();
    if (!config.enabled) return;
    VocalTractDiagnostics local;
    double shiftSum = 0.0;
    uint32_t shiftCount = 0u;
    for (FormantSegment& seg : plan.segments) {
        if (seg.isSilence) continue;
        const auto id = static_cast<EnglishPhoneme>(seg.symbolId);
        if (!englishPhonemeIsValid(id)) continue;
        const ArticulatoryTarget target = ArticulatoryTable::target(id);
        const bool diphthong = ArticulatoryTable::isDiphthong(id);
        const ArticulatoryTarget end = ArticulatoryTable::diphthongEnd(id);
        const FormantPhonemeParams before = seg.target;
        seg.target = acousticParamsFor(target, before, config,
                                       diphthong ? &end : nullptr);
        ++local.segmentsVisited;
        const EnglishPhonemeFeatures f = EnglishPhonemeTraits::features(id);
        if (f.vowel) ++local.vowelSegments;
        else ++local.consonantSegments;
        if (diphthong) ++local.diphthongs;
        if (seg.target.nasal > 0.01f) ++local.nasalSegments;
        if (before.noiseCenter != seg.target.noiseCenter)
            ++local.noiseShapedSegments;
        const float shift = std::max(
            std::max(std::abs(seg.target.f1 - before.f1),
                     std::abs(seg.target.f2 - before.f2)),
            std::abs(seg.target.f3 - before.f3));
        local.maxNoiseCenterShiftHz = std::max(
            local.maxNoiseCenterShiftHz,
            std::abs(seg.target.noiseCenter - before.noiseCenter));
        if (shift > 0.01f) {
            local.maxFormantShiftHz = std::max(local.maxFormantShiftHz, shift);
            shiftSum += shift;
            ++shiftCount;
        }
    }
    local.meanAbsFormantShiftHz =
        shiftCount > 0u ? static_cast<float>(shiftSum / shiftCount) : 0.0f;
    if (diagnostics) *diagnostics = local;
}
