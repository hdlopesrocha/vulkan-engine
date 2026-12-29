// CPU-only tests + diagnostic signals for the vocal-tract/articulatory model.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include "src/core/voice/WavCodec.hpp"
#include "src/core/voice/coarticulation/CoarticulationModel.hpp"
#include "src/core/voice/formant/EnglishFormantTable.hpp"
#include "src/core/voice/formant/FormantSynthesizer.hpp"
#include "src/core/voice/identity/VoiceIdentityPresets.hpp"
#include "src/core/voice/phoneme/EnglishPhonemeEngine.hpp"
#include "src/core/voice/phoneme/EnglishPhonemeTraits.hpp"
#include "src/core/voice/prosody/ProsodyEngine.hpp"
#include "src/core/voice/streaming/SpeechStreamingEngine.hpp"
#include "src/core/voice/tract/ArticulatoryTable.hpp"
#include "src/core/voice/tract/ArticulatoryTarget.hpp"
#include "src/core/voice/tract/VocalTractConfig.hpp"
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
constexpr double kPi = 3.14159265358979323846;

FormantSynthesisPlan makePlan(const std::vector<EnglishPhoneme>& phones,
                              double secondsEach, int fs = 48000,
                              bool applyTract = true) {
    FormantSynthesisPlan plan;
    plan.sampleRate = fs;
    plan.seed = 77u;
    uint64_t cursor = 0;
    for (EnglishPhoneme ph : phones) {
        FormantSegment seg;
        seg.symbolId = static_cast<uint16_t>(ph);
        seg.startFrame = cursor;
        seg.frameCount = static_cast<uint32_t>(std::max<double>(
            1.0, static_cast<double>(std::llround(secondsEach * fs))));
        seg.target = EnglishFormantTable::params(ph);
        seg.amplitude = 1.0f;
        if (englishPhonemeIsVowel(ph)) seg.stress = 1.0f;
        plan.segments.push_back(seg);
        cursor += seg.frameCount;
    }
    plan.totalFrames = cursor;
    if (applyTract) VocalTractModel::apply(plan);
    return plan;
}

std::vector<float> render(const FormantSynthesisPlan& plan,
                          FormantVoice voice = FormantVoice::neutral(),
                          std::size_t block = 480) {
    FormantSynthesizer synth;
    FormantSynthConfig cfg;
    cfg.sampleRate = plan.sampleRate;
    std::string err;
    if (!synth.prepare(plan, voice, cfg, &err)) return {};
    std::vector<float> out;
    out.reserve(static_cast<std::size_t>(plan.totalFrames));
    std::vector<float> b(block, 0.0f);
    while (true) {
        const std::size_t n = synth.renderBlock(b.data(), block);
        if (n == 0u) break;
        out.insert(out.end(), b.begin(), b.begin() + n);
        if (out.size() > static_cast<std::size_t>(plan.totalFrames) + 4096u)
            break;
    }
    return out;
}

double rms(const std::vector<float>& x, std::size_t begin = 0,
           std::size_t count = 0) {
    if (count == 0u) count = x.size();
    const std::size_t end = std::min(x.size(), begin + count);
    if (begin >= end) return 0.0;
    double s = 0.0;
    for (std::size_t i = begin; i < end; ++i)
        s += static_cast<double>(x[i]) * x[i];
    return std::sqrt(s / static_cast<double>(end - begin));
}

// Simple DFT spectral centroid and band ratio over a steady window.
struct Spectrum {
    double centroid = 0.0;
    double lowRatio = 0.0;
    double highRatio = 0.0;
};

Spectrum spectrum(const std::vector<float>& pcm, double fs = 48000.0,
                  std::size_t start = 0, std::size_t length = 4096) {
    if (pcm.size() < start + length)
        start = pcm.size() > length ? pcm.size() - length : 0;
    if (pcm.size() < start + length) length = pcm.size() - start;
    Spectrum s;
    if (length < 64u) return s;
    const int bins = 96;
    double num = 0.0, den = 0.0;
    double low = 0.0, high = 0.0, total = 0.0;
    for (int k = 1; k <= bins; ++k) {
        const double f = static_cast<double>(k) * (6000.0 / bins);
        const double w = 2.0 * kPi * f / fs;
        double re = 0.0, im = 0.0;
        for (std::size_t n = 0; n < length; ++n) {
            const double win = 0.5 - 0.5 * std::cos(2.0 * kPi *
                static_cast<double>(n) / static_cast<double>(length - 1u));
            const double v = pcm[start + n] * win;
            re += v * std::cos(w * static_cast<double>(n));
            im -= v * std::sin(w * static_cast<double>(n));
        }
        const double p = re * re + im * im;
        num += f * p;
        den += p;
        total += p;
        if (f <= 700.0) low += p;
        if (f >= 1800.0) high += p;
    }
    s.centroid = den > 1e-12 ? num / den : 0.0;
    s.lowRatio = total > 1e-12 ? low / total : 0.0;
    s.highRatio = total > 1e-12 ? high / total : 0.0;
    return s;
}

std::vector<float> buildTextPcm(const std::string& text,
                                const VoiceIdentityProfile& profile,
                                const ProsodyConfig& prosody,
                                FormantSynthesisPlan* planOut = nullptr) {
    EnglishPronunciationPlan pp;
    std::string err;
    if (!EnglishPhonemeEngine::analyze(text, pp, &err)) return {};
    FormantSynthesisPlan plan;
    FormantSynthConfig cfg;
    if (!ProsodyEngine::buildSynthesisPlan(pp, profile.toFormantVoice(), cfg,
                                           prosody, plan, &err))
        return {};
    if (planOut) *planOut = plan;
    return render(plan, profile.toFormantVoice());
}

}  // namespace

int main(int argc, char** argv) {
    std::string wavDir;
    if (argc >= 3 && std::string(argv[1]) == "--wav-dir") wavDir = argv[2];

    // Articulatory target validity, interpolation and vowel/consonant
    // distinctions.
    {
        check(ArticulatoryTable::validate(), "articulatory table validates");
        bool allValid = true;
        int vowels = 0, consonants = 0, nasalCount = 0;
        for (std::size_t i = 0; i < kEnglishPhonemeCount; ++i) {
            const EnglishPhoneme ph = static_cast<EnglishPhoneme>(i);
            const ArticulatoryTarget t = ArticulatoryTable::target(ph);
            if (!t.valid()) allValid = false;
            if (englishPhonemeIsVowel(ph)) ++vowels;
            else ++consonants;
            if (t.velum > 0.5f) ++nasalCount;
        }
        check(allValid && vowels == 15 && consonants == 24 && nasalCount == 3,
              "all 39 phonemes have valid targets and 3 oral-closure nasals");
        const ArticulatoryTarget iy =
            ArticulatoryTable::target(EnglishPhoneme::IY);
        const ArticulatoryTarget aa =
            ArticulatoryTable::target(EnglishPhoneme::AA);
        const ArticulatoryTarget uw =
            ArticulatoryTable::target(EnglishPhoneme::UW);
        const ArticulatoryTarget er =
            ArticulatoryTable::target(EnglishPhoneme::ER);
        const ArticulatoryTarget ah =
            ArticulatoryTable::target(EnglishPhoneme::AH);
        check(iy.tongueHeight > aa.tongueHeight + 0.5f &&
                  uw.tongueHeight > aa.tongueHeight + 0.5f,
              "high vowels have higher tongue targets than low");
        check(iy.tongueBackness < aa.tongueBackness &&
                  iy.tongueBackness < uw.tongueBackness,
              "front/back vowel distinction");
        check(uw.lipRounding > 0.9f && iy.lipRounding < 0.1f,
              "rounded/unrounded distinction");
        check(er.rhotic > 0.9f && ah.rhotic < 0.1f,
              "rhotic vowel target present");
        check(iy.distanceTo(aa) > 0.8f && iy.distanceTo(uw) > 0.5f &&
                  er.distanceTo(ah) > 0.5f,
              "vowel articulatory targets distinct");
        // Every diphthong has distinct end target.
        for (EnglishPhoneme ph : {EnglishPhoneme::AW, EnglishPhoneme::AY,
                                  EnglishPhoneme::EY, EnglishPhoneme::OW,
                                  EnglishPhoneme::OY}) {
            check(ArticulatoryTable::isDiphthong(ph), "diphthong flagged");
            const ArticulatoryTarget s = ArticulatoryTable::target(ph);
            const ArticulatoryTarget e = ArticulatoryTable::diphthongEnd(ph);
            check(s.valid() && e.valid() &&
                      s.distanceTo(e) > 0.15f,
                  "diphthong start/end articulatory targets differ");
        }
        // Bilabial/velar/alveolar location distinctions and closure.
        const ArticulatoryTarget p =
            ArticulatoryTable::target(EnglishPhoneme::P);
        const ArticulatoryTarget k =
            ArticulatoryTable::target(EnglishPhoneme::K);
        const ArticulatoryTarget s =
            ArticulatoryTable::target(EnglishPhoneme::S);
        check(p.constrictionLocation > 0.9f &&
                  k.constrictionLocation < 0.3f &&
                  s.constrictionLocation > 0.55f &&
                  s.constrictionLocation < 0.68f,
              "constriction place coordinates");
        check(p.constrictionDegree > 0.95f &&
                  s.constrictionDegree > 0.4f &&
                  s.constrictionDegree < 0.8f &&
                  iy.constrictionDegree < 0.2f,
              "constriction degree distinguishes stops/fricatives/open vowels");
        // Interpolation and sanitization.
        ArticulatoryTarget mid = ArticulatoryTarget::interpolate(iy, uw, 0.5f);
        check(mid.valid() &&
                  std::abs(mid.tongueHeight - 0.5f * (iy.tongueHeight +
                                                      uw.tongueHeight)) < 1e-5f &&
                  mid.lipRounding > 0.45f && mid.lipRounding < 0.55f,
              "articulatory interpolation midpoint");
        ArticulatoryTarget bad;
        bad.tongueHeight = 3.0f;
        bad.lipRounding = -2.0f;
        bad.velum = 4.0f;
        bad.rhotic = -1.0f;
        bad.sanitize();
        check(bad.valid() && bad.tongueHeight == 1.0f &&
                  bad.lipRounding == 0.0f && bad.velum == 1.0f &&
                  bad.rhotic == 0.0f,
              "articulatory sanitize clamps bounds");
    }

    // Articulatory -> acoustic mapping: vowel formants/bandwidths, noise
    // shaping, nasal coupling, source field preservation and config control.
    {
        bool finite = true, monotonic = true;
        for (std::size_t i = 0; i < kEnglishPhonemeCount; ++i) {
            const EnglishPhoneme ph = static_cast<EnglishPhoneme>(i);
            const ArticulatoryTarget t = ArticulatoryTable::target(ph);
            const FormantPhonemeParams base = EnglishFormantTable::params(ph);
            const FormantPhonemeParams mapped =
                VocalTractModel::acousticParamsFor(t, base);
            if (!std::isfinite(mapped.f1) || !std::isfinite(mapped.f2) ||
                !std::isfinite(mapped.f3) || !std::isfinite(mapped.f4) ||
                !std::isfinite(mapped.noiseCenter) ||
                !std::isfinite(mapped.noiseBandwidth))
                finite = false;
            if (!(mapped.f1 > 0.0f && mapped.f1 < mapped.f2 &&
                  mapped.f2 < mapped.f3 && mapped.f3 < mapped.f4))
                monotonic = false;
            if (mapped.closure != base.closure || mapped.burst != base.burst ||
                mapped.voiced != base.voiced || mapped.noise != base.noise ||
                mapped.amplitude != base.amplitude ||
                mapped.durationSeconds != base.durationSeconds)
                finite = false;
            if (mapped.bw1 <= 0.0f || mapped.bw2 <= 0.0f ||
                mapped.bw3 <= 0.0f || mapped.bw4 <= 0.0f)
                monotonic = false;
        }
        check(finite && monotonic,
              "all phoneme acoustic mappings finite/monotonic and preserve source fields");
        auto mapPhone = [](EnglishPhoneme ph,
                           const VocalTractConfig& cfg = VocalTractConfig{}) {
            return VocalTractModel::acousticParamsFor(
                ArticulatoryTable::target(ph), EnglishFormantTable::params(ph),
                cfg);
        };
        const FormantPhonemeParams iy = mapPhone(EnglishPhoneme::IY);
        const FormantPhonemeParams aa = mapPhone(EnglishPhoneme::AA);
        const FormantPhonemeParams uw = mapPhone(EnglishPhoneme::UW);
        const FormantPhonemeParams er = mapPhone(EnglishPhoneme::ER);
        const FormantPhonemeParams ah = mapPhone(EnglishPhoneme::AH);
        check(iy.f1 < aa.f1 && iy.f1 < uw.f1,
              "high vowels have lower F1 than low vowel");
        check(iy.f2 > aa.f2 && uw.f2 < iy.f2,
              "front/back and rounding affect F2");
        check(er.f3 < ah.f3, "rhotic lowers F3");
        auto distinct = [](const FormantPhonemeParams& a,
                           const FormantPhonemeParams& b) {
            return std::abs(a.f1 - b.f1) + std::abs(a.f2 - b.f2) +
                       std::abs(a.f3 - b.f3) >
                   30.0f;
        };
        check(distinct(iy, aa) && distinct(iy, uw) && distinct(aa, uw),
              "vowel acoustic targets distinct");
        // Noise shaping by place/sibilance.
        const float sCenter = mapPhone(EnglishPhoneme::S).noiseCenter;
        const float shCenter = mapPhone(EnglishPhoneme::SH).noiseCenter;
        const float fCenter = mapPhone(EnglishPhoneme::F).noiseCenter;
        const float pCenter = mapPhone(EnglishPhoneme::P).noiseCenter;
        const float tCenter = mapPhone(EnglishPhoneme::T).noiseCenter;
        const float kCenter = mapPhone(EnglishPhoneme::K).noiseCenter;
        check(sCenter > shCenter && shCenter > fCenter,
              "sibilant/place noise centers ordered S > SH > F");
        check(tCenter > pCenter && kCenter != pCenter,
              "plosive place noise centers differ");
        // Nasal coupling and configuration control.
        const FormantPhonemeParams m = mapPhone(EnglishPhoneme::M);
        check(m.nasal > 0.9f && iy.nasal < 0.05f,
              "velum opens nasal target only for nasals");
        VocalTractConfig noNasal;
        noNasal.nasalCoupling = 0.0f;
        check(mapPhone(EnglishPhoneme::M, noNasal).nasal < 0.01f,
              "nasal coupling config disables nasal target");
        VocalTractConfig disabled;
        disabled.enabled = false;
        const FormantPhonemeParams raw =
            mapPhone(EnglishPhoneme::IY, disabled);
        check(raw.f1 == EnglishFormantTable::params(EnglishPhoneme::IY).f1 &&
                  raw.f2 == EnglishFormantTable::params(EnglishPhoneme::IY).f2,
              "disabled vocal tract returns baseline");
        VocalTractConfig invalid;
        invalid.tongueCoupling = 5.0f;
        check(!invalid.valid(), "invalid tract config rejected");
        invalid.sanitize();
        check(invalid.valid(), "tract config sanitize");
        // Diphthong endpoint mapping.
        const FormantPhonemeParams ay = mapPhone(EnglishPhoneme::AY);
        check(ay.f1End > 0.0f && ay.f2End > ay.f1End &&
                  ay.f3End > ay.f2End,
              "diphthong endpoints mapped finite/monotonic");
    }

    // Plan-level application & diagnostics; silence untouched.
    {
        FormantSynthesisPlan plan = makePlan({
            EnglishPhoneme::AA, EnglishPhoneme::IY, EnglishPhoneme::UW,
            EnglishPhoneme::P, EnglishPhoneme::T, EnglishPhoneme::K,
            EnglishPhoneme::S, EnglishPhoneme::SH, EnglishPhoneme::F,
            EnglishPhoneme::CH, EnglishPhoneme::M, EnglishPhoneme::N,
            EnglishPhoneme::L, EnglishPhoneme::R, EnglishPhoneme::W,
            EnglishPhoneme::Y}, 0.12, 48000, false);
        FormantSegment silence;
        silence.symbolId = 0;
        silence.startFrame = plan.totalFrames;
        silence.frameCount = 2400;
        silence.isSilence = true;
        silence.target.f1 = 500.0f; silence.target.f2 = 1500.0f;
        silence.target.f3 = 2500.0f; silence.target.f4 = 3500.0f;
        silence.target.voiced = 0.0f; silence.target.noise = 0.0f;
        silence.amplitude = 0.0f;
        plan.segments.push_back(silence);
        plan.totalFrames += silence.frameCount;
        VocalTractDiagnostics diag;
        const FormantPhonemeParams silenceBefore = plan.segments.back().target;
        VocalTractModel::apply(plan, VocalTractConfig{}, &diag);
        check(diag.segmentsVisited == 16u && diag.vowelSegments == 3u &&
                  diag.consonantSegments == 13u && diag.nasalSegments >= 2u &&
                  diag.noiseShapedSegments > 0u && diag.maxFormantShiftHz >= 0.0f,
              "vocal tract diagnostics populated");
        check(plan.segments.back().target.f1 == silenceBefore.f1 &&
                  plan.segments.back().target.noise == silenceBefore.noise,
              "silence segment untouched by tract model");
        bool finite = true;
        for (const FormantSegment& s : plan.segments)
            if (!std::isfinite(s.target.f1) || !std::isfinite(s.target.f2) ||
                !std::isfinite(s.target.noiseCenter))
                finite = false;
        check(finite && plan.valid(), "tract-applied plan valid/finite");
        // Reapplying disabled config is a no-op.
        FormantSynthesisPlan copy = plan;
        VocalTractConfig off;
        off.enabled = false;
        VocalTractModel::apply(copy, off);
        bool same = true;
        for (std::size_t i = 0; i < copy.segments.size(); ++i)
            if (copy.segments[i].target.f1 != plan.segments[i].target.f1 ||
                copy.segments[i].target.f2 != plan.segments[i].target.f2 ||
                copy.segments[i].target.noiseCenter !=
                    plan.segments[i].target.noiseCenter)
                same = false;
        check(same, "disabled tract apply is no-op");
    }

    // Vowel sustained rendering, distinct spectral character, stability.
    {
        std::vector<FormantSynthesisPlan> plans;
        std::vector<Spectrum> spectra(15);
        const EnglishPhoneme vowels[] = {
            EnglishPhoneme::AA, EnglishPhoneme::AE, EnglishPhoneme::AH,
            EnglishPhoneme::AO, EnglishPhoneme::AW, EnglishPhoneme::AY,
            EnglishPhoneme::EH, EnglishPhoneme::ER, EnglishPhoneme::EY,
            EnglishPhoneme::IH, EnglishPhoneme::IY, EnglishPhoneme::OW,
            EnglishPhoneme::OY, EnglishPhoneme::UH, EnglishPhoneme::UW};
        bool finiteBounded = true;
        for (int i = 0; i < 15; ++i) {
            const FormantSynthesisPlan plan = makePlan({vowels[i]}, 0.5);
            plans.push_back(plan);
            const std::vector<float> pcm = render(plan);
            spectra[i] = spectrum(pcm);
            if (pcm.empty()) finiteBounded = false;
            for (float v : pcm)
                if (!std::isfinite(v) || std::abs(v) > 1.0f)
                    finiteBounded = false;
            check(rms(pcm) > 0.001, "vowel audible");
        }
        check(finiteBounded, "all 15 vowels finite/bounded");
        // IY high-front should have higher spectral centroid than AA/UW low/back.
        const double centroidIY = spectra[10].centroid;
        const double centroidAA = spectra[0].centroid;
        const double centroidUW = spectra[14].centroid;
        check(std::abs(centroidIY - centroidAA) > 10.0 &&
                  std::abs(centroidIY - centroidUW) > 5.0 &&
                  centroidIY > 0.0 && centroidAA > 0.0 && centroidUW > 0.0,
              "high-front vowel spectral centroid distinct from low/back vowels");
        // Sustained vowel stability: early vs late centroid/RMS consistent.
        const FormantSynthesisPlan aaPlan = makePlan({EnglishPhoneme::AA}, 1.5);
        const std::vector<float> aaPcm = render(aaPlan);
        const double earlyRms = rms(aaPcm, 12000, 12000);
        const double lateRms = rms(aaPcm, 48000, 12000);
        check(earlyRms > 0.001 &&
                  std::abs(earlyRms - lateRms) / std::max(earlyRms, lateRms) <
                      0.25,
              "sustained vowel RMS stable");
        const double earlyCentroid = spectrum(aaPcm, 48000, 12000, 4096).centroid;
        const double lateCentroid = spectrum(aaPcm, 48000, 48000, 4096).centroid;
        check(earlyCentroid > 200.0 && lateCentroid > 200.0 &&
                  std::abs(earlyCentroid - lateCentroid) /
                          earlyCentroid < 0.15,
              "sustained vowel spectral centroid stable");
        // Block-size invariance with tract + glottal + nasal filter.
        const std::vector<float> b64 = render(aaPlan, FormantVoice::neutral(), 64);
        const std::vector<float> b480 = render(aaPlan, FormantVoice::neutral(), 480);
        check(b64 == aaPcm && b480 == aaPcm,
              "tract synthesis block-size invariant");
    }

    // Consonant articulation: closures/releases, noise shaping, affricate,
    // nasal coupling, approximants and voiced/unvoiced distinctions.
    {
        // Stops P/T/K: closure quieter than release/vowel.
        for (EnglishPhoneme stop : {EnglishPhoneme::P, EnglishPhoneme::T,
                                    EnglishPhoneme::K}) {
            const FormantSynthesisPlan plan =
                makePlan({stop, EnglishPhoneme::AA}, 0.12);
            const std::vector<float> pcm = render(plan);
            const uint32_t stopFrames = plan.segments[0].frameCount;
            const double closureRms =
                rms(pcm, 0, static_cast<std::size_t>(stopFrames * 0.35));
            const double burstRms = rms(pcm,
                static_cast<std::size_t>(stopFrames * 0.58),
                static_cast<std::size_t>(stopFrames * 0.42));
            check(!pcm.empty() && closureRms < burstRms * 0.8 &&
                      burstRms > 0.0005,
                  "stop closure quiet, release audible");
            check(plan.segments[0].target.closure > 0.0f &&
                      plan.segments[0].target.burst > 0.0f,
                  "stop closure/burst preserved through tract model");
        }
        // Fricative noise spectral centroid ordering S > SH > F.
        auto fricCentroid = [](EnglishPhoneme ph) {
            const FormantSynthesisPlan plan = makePlan({ph}, 0.25);
            const std::vector<float> pcm = render(plan);
            return spectrum(pcm, 48000, 4800, 4096).centroid;
        };
        const double sC = fricCentroid(EnglishPhoneme::S);
        const double shC = fricCentroid(EnglishPhoneme::SH);
        const double fC = fricCentroid(EnglishPhoneme::F);
        check(sC > shC && shC > fC,
              "fricative spectral centroids ordered S > SH > F");
        // Affricate CH: closure quieter, frication tail present.
        const FormantSynthesisPlan chPlan =
            makePlan({EnglishPhoneme::CH, EnglishPhoneme::AA}, 0.12);
        const std::vector<float> chPcm = render(chPlan);
        const uint32_t chFrames = chPlan.segments[0].frameCount;
        check(rms(chPcm, 0, chFrames / 5u) <
                  rms(chPcm, chFrames, chFrames / 2u),
              "affricate closure then release/vowel energy");
        // Nasal coupling: nasal target increases low-frequency ratio vs same
        // synthetic vowel/segment without nasal.
        FormantSynthesisPlan nasalPlan = makePlan({EnglishPhoneme::AA}, 0.4, 48000, false);
        const std::vector<float> plainPcm = render(nasalPlan);
        nasalPlan.segments[0].target.nasal = 0.85f;
        const std::vector<float> nasalPcm = render(nasalPlan);
        const Spectrum plainSpec = spectrum(plainPcm, 48000, 4800, 8192);
        const Spectrum nasalSpec = spectrum(nasalPcm, 48000, 4800, 8192);
        check(nasalSpec.lowRatio > plainSpec.lowRatio &&
                  rms(nasalPcm) > 0.0005,
              "nasal coupling shifts spectrum toward low frequency");
        // Approximants/glides L,R,W,Y distinct periodic voiced sounds.
        std::vector<std::vector<float>> approx;
        for (EnglishPhoneme ph : {EnglishPhoneme::L, EnglishPhoneme::R,
                                  EnglishPhoneme::W, EnglishPhoneme::Y}) {
            FormantSynthesisPlan p = makePlan({ph}, 0.3);
            const std::vector<float> pcm = render(p);
            check(pcm.size() > 1000u && rms(pcm) > 0.0005,
                  "approximant/glide audible");
            approx.push_back(pcm);
        }
        check(approx[0] != approx[1] && approx[1] != approx[3] &&
                  approx[2] != approx[3],
              "approximants/glides distinct");
        // Voiced vs unvoiced fricative contrast in rendered output and spectrum.
        FormantSynthesisPlan sPlan = makePlan({EnglishPhoneme::S}, 0.2);
        FormantSynthesisPlan zPlan = makePlan({EnglishPhoneme::Z}, 0.2);
        const std::vector<float> sPcm = render(sPlan);
        const std::vector<float> zPcm = render(zPlan);
        check(sPcm != zPcm && rms(zPcm) > 0.0005,
              "voiced/unvoiced fricatives differ audibly");
    }

    // Full pipeline coarticulation/tract integration and streaming safety.
    {
        const std::string text =
            "See, say, cat, father, boot, book. The quick brown fox jumps "
            "over the lazy dog.";
        const VoiceIdentityProfile profile = VoiceIdentityPresets::midRange();
        FormantSynthesisPlan plan;
        const std::vector<float> pcm = buildTextPcm(
            text, profile, ProsodyConfig{}, &plan);
        check(plan.valid() && !pcm.empty(), "pipeline tract plan valid");
        bool finite = true;
        for (float v : pcm)
            if (!std::isfinite(v) || std::abs(v) > 1.0f) finite = false;
        check(finite, "pipeline output finite/bounded");
        bool hasVowelScale = false, hasObstruentScale = false;
        for (const FormantSegment& seg : plan.segments) {
            if (seg.isSilence) continue;
            const EnglishPhoneme ph = static_cast<EnglishPhoneme>(seg.symbolId);
            if (englishPhonemeIsVowel(ph) &&
                seg.formantTransitionScale > 0.8f)
                hasVowelScale = true;
            if (!englishPhonemeIsVowel(ph) &&
                seg.formantTransitionScale < 0.8f)
                hasObstruentScale = true;
        }
        check(hasVowelScale && hasObstruentScale,
              "tract + coarticulation transition scales integrated");
        const std::vector<float> pcm2 = buildTextPcm(text, profile, ProsodyConfig{});
        check(pcm == pcm2, "pipeline deterministic");
        // Streaming engine with tract + coarticulation + glottal.
        SpeechStreamingEngine engine;
        SpeechStreamConfig cfg;
        cfg.maxVoices = 2;
        cfg.blocksPerVoice = 8;
        cfg.workerCount = 1;
        std::string err;
        check(engine.configure(cfg, &err), "streaming config");
        check(engine.submitPlan(0, plan, profile.toFormantVoice(), 1.0f, 0.0f,
                                &err),
              "submit tract plan");
        const auto start = std::chrono::steady_clock::now();
        while (engine.voiceDiagnostics(0).producedBlocks == 0u &&
               std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now() - start).count() < 3000) {
            std::this_thread::sleep_for(std::chrono::microseconds(100));
        }
        std::vector<float> block(960, 0.0f);
        engine.render(block.data(), 480);
        bool outFinite = true;
        for (float v : block)
            if (!std::isfinite(v) || std::abs(v) > 1.0f) outFinite = false;
        check(outFinite && engine.voiceDiagnostics(0).producedBlocks > 0u,
              "streaming tract output finite and produced");
        check(engine.submitPlan(0, plan, profile.toFormantVoice(), 1.0f, 0.0f,
                                &err),
              "replace tract plan");
        engine.cancelVoice(0);
        engine.shutdown();

        // Extreme valid voice/filter settings remain stable.
        FormantSynthesisPlan extremePlan = makePlan({EnglishPhoneme::AA}, 0.4);
        bool extremeStable = true;
        for (float scale : {0.75f, 1.35f}) {
            for (float bw : {0.5f, 2.0f}) {
                FormantVoice v = FormantVoice::neutral();
                v.formantScale = scale;
                v.formantBandwidthScale = bw;
                v.baseF0Hz = (scale < 1.0f) ? 70.0f : 320.0f;
                v.spectralBrightness = (bw < 1.0f) ? 0.0f : 1.0f;
                v.breathiness = 0.8f;
                v.roughness = 0.8f;
                const std::vector<float> out = render(extremePlan, v, 256);
                if (out.empty()) extremeStable = false;
                for (float x : out)
                    if (!std::isfinite(x) || std::abs(x) > 1.0f)
                        extremeStable = false;
            }
        }
        check(extremeStable, "extreme tract/filter settings stable/bounded");

        // Concurrent speakers independent with tract pipeline.
        const std::string textA = "cat";
        const std::string textB = "boot";
        FormantSynthesisPlan planA, planB;
        const VoiceIdentityProfile low = VoiceIdentityPresets::lowerPitched();
        const VoiceIdentityProfile high = VoiceIdentityPresets::higherPitched();
        const std::vector<float> refA = buildTextPcm(textA, low, ProsodyConfig{}, &planA);
        const std::vector<float> refB = buildTextPcm(textB, high, ProsodyConfig{}, &planB);
        FormantSynthesizer sA, sB;
        FormantSynthConfig scfg;
        check(sA.prepare(planA, low.toFormantVoice(), scfg, &err) &&
                  sB.prepare(planB, high.toFormantVoice(), scfg, &err),
              "two concurrent tract synths prepare");
        std::vector<float> outA, outB;
        std::vector<float> ba(480), bb(480);
        while (true) {
            const std::size_t na = sA.renderBlock(ba.data(), 480);
            const std::size_t nb = sB.renderBlock(bb.data(), 480);
            if (na == 0u && nb == 0u) break;
            outA.insert(outA.end(), ba.begin(), ba.begin() + na);
            outB.insert(outB.end(), bb.begin(), bb.begin() + nb);
        }
        check(outA == refA && outB == refB && outA != outB,
              "concurrent tract speaker states independent");
        // Cancellation/restart.
        sA.cancel();
        std::vector<float> tmp(480, 2.0f);
        check(sA.renderBlock(tmp.data(), 480) == 0u &&
                  std::all_of(tmp.begin(), tmp.end(),
                              [](float v) { return v == 0.0f; }),
              "tract synth cancellation silence");
        check(sA.prepare(planA, low.toFormantVoice(), scfg, &err),
              "tract synth restart");
        std::vector<float> restart(planA.totalFrames);
        sA.renderBlock(restart.data(), restart.size());
        check(restart == refA, "tract synth restart deterministic");
        // Long-running stability (5 s).
        FormantSynthesisPlan longPlan =
            makePlan({EnglishPhoneme::AA}, 5.0);
        const std::vector<float> longPcm = render(longPlan, FormantVoice::neutral(), 480);
        bool longOk = longPcm.size() > 200000u;
        for (float v : longPcm)
            if (!std::isfinite(v) || std::abs(v) > 1.0f) longOk = false;
        check(longOk, "5 s tract synthesis stable");
    }

    // Listening WAVs and performance measurements.
    {
        if (!wavDir.empty()) {
            std::error_code ec;
            std::filesystem::create_directories(wavDir, ec);
            auto write = [&](const std::string& name,
                             const std::vector<float>& pcm) {
                std::string err;
                WavCodec::writeMono16(wavDir + "/" + name, pcm, 48000, &err);
            };
            const EnglishPhoneme vowels[] = {
                EnglishPhoneme::IY, EnglishPhoneme::IH, EnglishPhoneme::EY,
                EnglishPhoneme::EH, EnglishPhoneme::AE, EnglishPhoneme::AA,
                EnglishPhoneme::AO, EnglishPhoneme::OW, EnglishPhoneme::UH,
                EnglishPhoneme::UW, EnglishPhoneme::AH, EnglishPhoneme::ER,
                EnglishPhoneme::AY, EnglishPhoneme::AW, EnglishPhoneme::OY};
            const char* vowelNames[] = {"iy", "ih", "ey", "eh", "ae", "aa",
                "ao", "ow", "uh", "uw", "ah", "er", "ay", "aw", "oy"};
            for (int i = 0; i < 15; ++i) {
                FormantSynthesisPlan p = makePlan({vowels[i]}, 0.6);
                write(std::string("vowel_") + vowelNames[i] + ".wav",
                      render(p));
            }
            for (auto [ph, name] : {std::pair{EnglishPhoneme::P, "p"},
                                    {EnglishPhoneme::T, "t"},
                                    {EnglishPhoneme::K, "k"},
                                    {EnglishPhoneme::S, "s"},
                                    {EnglishPhoneme::SH, "sh"},
                                    {EnglishPhoneme::F, "f"},
                                    {EnglishPhoneme::CH, "ch"},
                                    {EnglishPhoneme::M, "m"},
                                    {EnglishPhoneme::L, "l"},
                                    {EnglishPhoneme::R, "r"}}) {
                FormantSynthesisPlan p = makePlan({ph, EnglishPhoneme::AA}, 0.18);
                write(std::string("consonant_") + name + "_aa.wav",
                      render(p));
            }
            const VoiceIdentityProfile profile =
                VoiceIdentityPresets::midRange();
            const char* sentences[] = {
                "See, say, cat, father, boot, book.",
                "The quick brown fox jumps over the lazy dog.",
                "Are you ready? What are you doing?"};
            const char* names[] = {"vowels_sentence", "quick_brown_fox",
                                   "questions"};
            for (int i = 0; i < 3; ++i) {
                ProsodyConfig pc;
                if (i == 2) pc.style = ProsodyStyle::Question;
                write(std::string("sentence_") + names[i] + ".wav",
                      buildTextPcm(sentences[i], profile, pc));
            }
            ProsodyConfig slowCfg;
            slowCfg.speakingRate = 0.75f;
            ProsodyConfig fastCfg;
            fastCfg.speakingRate = 1.5f;
            write("rate_slow.wav",
                  buildTextPcm("The quick brown fox jumps over the lazy dog.",
                               profile, slowCfg));
            write("rate_fast.wav",
                  buildTextPcm("The quick brown fox jumps over the lazy dog.",
                               profile, fastCfg));
        }

        // Performance: tract pass + full synthesis.
        const VoiceIdentityProfile profile = VoiceIdentityPresets::midRange();
        FormantSynthesisPlan plan;
        std::vector<float> pcm = buildTextPcm(
            "The quick brown fox jumps over the lazy dog, and then it keeps "
            "running through the forest for a while.",
            profile, ProsodyConfig{}, &plan);
        (void)pcm;
        std::vector<double> applyMs, synthMs;
        for (int i = 0; i < 9; ++i) {
            FormantSynthesisPlan copy = plan;
            const auto t0 = std::chrono::steady_clock::now();
            VocalTractModel::apply(copy);
            const auto t1 = std::chrono::steady_clock::now();
            applyMs.push_back(std::chrono::duration<double, std::milli>(
                t1 - t0).count());
            const std::vector<float> out = render(copy);
            const auto t2 = std::chrono::steady_clock::now();
            (void)out;
            synthMs.push_back(std::chrono::duration<double, std::milli>(
                t2 - t1).count());
        }
        std::sort(applyMs.begin(), applyMs.end());
        std::sort(synthMs.begin(), synthMs.end());
        const double medApply = applyMs[applyMs.size() / 2u];
        const double medSynth = synthMs[synthMs.size() / 2u];
        const double audioMs = plan.durationSeconds() * 1000.0;
        std::cout << "BENCH tractApplyMs=" << medApply
                  << " synthMs=" << medSynth
                  << " audioMs=" << audioMs
                  << " realTimeFactor=" << (medApply + medSynth) / audioMs
                  << " segments=" << plan.segments.size()
                  << " iterations=9\n";
    }

    std::cout << (gFailures == 0 ? "PASS" : "FAIL")
              << " checks=" << gChecks << " failures=" << gFailures << "\n";
    return gFailures == 0 ? 0 : 1;
}
