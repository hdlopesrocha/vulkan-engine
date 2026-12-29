#include "src/core/voice/formant/EnglishFormantTable.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <string>

namespace {

FormantPhonemeParams makeVowel(float f1, float f2, float f3, float f4,
                               float duration = 0.115f) {
    FormantPhonemeParams p;
    p.f1 = f1; p.f2 = f2; p.f3 = f3; p.f4 = f4;
    p.bw1 = 80.0f; p.bw2 = 100.0f; p.bw3 = 140.0f; p.bw4 = 200.0f;
    p.voiced = 1.0f; p.noise = 0.0f;
    p.amplitude = 1.0f;
    p.durationSeconds = duration;
    return p;
}

FormantPhonemeParams makeDiphthong(float f1, float f2, float f3,
                                   float e1, float e2, float e3,
                                   float duration = 0.160f) {
    FormantPhonemeParams p = makeVowel(f1, f2, f3, 3500.0f, duration);
    p.f1End = e1; p.f2End = e2; p.f3End = e3;
    return p;
}

FormantPhonemeParams makeConsonant(float f1, float f2, float f3, float f4,
                                   float voiced, float noise,
                                   float noiseCenter, float noiseBandwidth,
                                   float amplitude, float duration) {
    FormantPhonemeParams p;
    p.f1 = f1; p.f2 = f2; p.f3 = f3; p.f4 = f4;
    p.voiced = voiced; p.noise = noise;
    p.noiseCenter = noiseCenter; p.noiseBandwidth = noiseBandwidth;
    p.amplitude = amplitude; p.durationSeconds = duration;
    return p;
}

// Initial acoustic estimates. Vowel targets are conventional phonetic
// starting points (documented in the phase report); consonant targets are
// locus/place approximations. They are project-authored editable seed values,
// not measured data or copied tables.
const std::array<FormantPhonemeParams, kEnglishPhonemeCount> kTable = [] {
    std::array<FormantPhonemeParams, kEnglishPhonemeCount> t{};
    auto set = [&](EnglishPhoneme ph, const FormantPhonemeParams& p) {
        t[static_cast<std::size_t>(ph)] = p;
    };
    // Vowels and diphthongs.
    set(EnglishPhoneme::AA, makeVowel(730, 1090, 2440, 3400));
    set(EnglishPhoneme::AE, makeVowel(660, 1720, 2410, 3400));
    set(EnglishPhoneme::AH, makeVowel(640, 1190, 2390, 3400, 0.100f));
    set(EnglishPhoneme::AO, makeVowel(570, 840, 2410, 3300));
    set(EnglishPhoneme::AW, makeDiphthong(660, 1200, 2400, 480, 1000, 2350));
    set(EnglishPhoneme::AY, makeDiphthong(730, 1090, 2440, 340, 2200, 3000));
    set(EnglishPhoneme::EH, makeVowel(530, 1840, 2480, 3400));
    set(EnglishPhoneme::ER, makeVowel(490, 1350, 1690, 3300, 0.120f));
    set(EnglishPhoneme::EY, makeDiphthong(530, 1840, 2480, 300, 2200, 3000));
    set(EnglishPhoneme::IH, makeVowel(390, 1990, 2550, 3500, 0.100f));
    set(EnglishPhoneme::IY, makeVowel(270, 2290, 3010, 3700, 0.120f));
    set(EnglishPhoneme::OW, makeDiphthong(570, 840, 2410, 350, 800, 2300));
    set(EnglishPhoneme::OY, makeDiphthong(570, 840, 2410, 340, 2100, 2900));
    set(EnglishPhoneme::UH, makeVowel(440, 1020, 2240, 3300, 0.100f));
    set(EnglishPhoneme::UW, makeVowel(300, 870, 2240, 3300, 0.120f));
    // Plosives: closure fraction, burst and aspirated noise.
    {
        FormantPhonemeParams p = makeConsonant(400, 1100, 2200, 3400, 0.0f,
                                               0.20f, 1000, 1600, 0.90f, 0.075f);
        p.closure = 0.55f; p.burst = 1.0f;
        set(EnglishPhoneme::P, p);
        p.voiced = 0.30f; p.noise = 0.03f; p.burst = 0.75f;
        set(EnglishPhoneme::B, p);
    }
    {
        FormantPhonemeParams p = makeConsonant(400, 1700, 2600, 3500, 0.0f,
                                               0.22f, 3600, 1800, 0.90f, 0.075f);
        p.closure = 0.50f; p.burst = 1.0f;
        set(EnglishPhoneme::T, p);
        p.voiced = 0.30f; p.noise = 0.03f; p.burst = 0.75f;
        set(EnglishPhoneme::D, p);
    }
    {
        FormantPhonemeParams p = makeConsonant(400, 1800, 2400, 3400, 0.0f,
                                               0.20f, 1900, 1500, 0.90f, 0.075f);
        p.closure = 0.50f; p.burst = 1.0f;
        set(EnglishPhoneme::K, p);
        p.voiced = 0.30f; p.noise = 0.03f; p.burst = 0.75f;
        set(EnglishPhoneme::G, p);
    }
    // Affricates.
    {
        FormantPhonemeParams p = makeConsonant(400, 1800, 2600, 3500, 0.0f,
                                               0.55f, 2800, 1600, 0.85f, 0.095f);
        p.closure = 0.30f; p.burst = 0.90f;
        set(EnglishPhoneme::CH, p);
        p.voiced = 0.30f; p.noise = 0.45f; p.burst = 0.65f;
        set(EnglishPhoneme::JH, p);
    }
    // Fricatives.
    set(EnglishPhoneme::F, makeConsonant(400, 1400, 2500, 3400, 0.0f, 0.50f,
                                         2200, 2400, 0.55f, 0.085f));
    {
        FormantPhonemeParams p = makeConsonant(400, 1400, 2500, 3400, 0.30f,
                                               0.45f, 2200, 2400, 0.55f, 0.085f);
        set(EnglishPhoneme::V, p);
    }
    set(EnglishPhoneme::TH, makeConsonant(400, 1600, 2600, 3500, 0.0f, 0.45f,
                                          3000, 2600, 0.50f, 0.085f));
    {
        FormantPhonemeParams p = makeConsonant(400, 1600, 2600, 3500, 0.30f,
                                               0.40f, 3000, 2600, 0.50f, 0.085f);
        set(EnglishPhoneme::DH, p);
    }
    set(EnglishPhoneme::S, makeConsonant(400, 1800, 2800, 3600, 0.0f, 0.75f,
                                         4800, 1600, 0.60f, 0.090f));
    {
        FormantPhonemeParams p = makeConsonant(400, 1800, 2800, 3600, 0.30f,
                                               0.60f, 4800, 1600, 0.60f, 0.090f);
        set(EnglishPhoneme::Z, p);
    }
    set(EnglishPhoneme::SH, makeConsonant(400, 2000, 2600, 3500, 0.0f, 0.80f,
                                          2900, 1800, 0.65f, 0.090f));
    {
        FormantPhonemeParams p = makeConsonant(400, 2000, 2600, 3500, 0.30f,
                                               0.60f, 2900, 1800, 0.65f, 0.090f);
        set(EnglishPhoneme::ZH, p);
    }
    set(EnglishPhoneme::HH, makeConsonant(500, 1500, 2500, 3400, 0.0f, 0.55f,
                                          1600, 2200, 0.45f, 0.070f));
    // Nasals (approximated with nasal weight and reduced amplitude).
    set(EnglishPhoneme::M, makeConsonant(250, 1000, 2200, 3200, 1.0f, 0.0f,
                                         1000, 1500, 0.65f, 0.075f));
    set(EnglishPhoneme::N, makeConsonant(250, 1500, 2500, 3300, 1.0f, 0.0f,
                                         1500, 1500, 0.65f, 0.075f));
    set(EnglishPhoneme::NG, makeConsonant(250, 1000, 2300, 3200, 1.0f, 0.0f,
                                          1000, 1500, 0.65f, 0.075f));
    t[static_cast<std::size_t>(EnglishPhoneme::M)].nasal = 1.0f;
    t[static_cast<std::size_t>(EnglishPhoneme::N)].nasal = 1.0f;
    t[static_cast<std::size_t>(EnglishPhoneme::NG)].nasal = 1.0f;
    // Liquids and glides.
    set(EnglishPhoneme::L, makeConsonant(360, 1300, 2700, 3400, 1.0f, 0.0f,
                                         1300, 1500, 0.78f, 0.065f));
    set(EnglishPhoneme::R, makeConsonant(450, 1200, 1600, 3200, 1.0f, 0.0f,
                                         1200, 1500, 0.76f, 0.065f));
    set(EnglishPhoneme::W, makeConsonant(300, 700, 2200, 3200, 1.0f, 0.0f,
                                         700, 1500, 0.75f, 0.055f));
    set(EnglishPhoneme::Y, makeConsonant(300, 2200, 3000, 3500, 1.0f, 0.0f,
                                         2200, 1500, 0.75f, 0.055f));
    return t;
}();

}  // namespace

const FormantPhonemeParams& EnglishFormantTable::params(EnglishPhoneme phoneme) {
    const auto index = static_cast<std::size_t>(phoneme);
    if (index >= kTable.size())
        return kTable[static_cast<std::size_t>(EnglishPhoneme::AH)];
    return kTable[index];
}

bool EnglishFormantTable::validate(std::string* error) {
    for (std::size_t i = 0; i < kTable.size(); ++i) {
        const FormantPhonemeParams& p = kTable[i];
        const float fs[5] = {p.f1, p.f2, p.f3, p.f4, p.noiseCenter};
        for (float f : fs) {
            if (!std::isfinite(f) || f < 50.0f || f > 10000.0f) {
                if (error) *error = "formant/noise frequency out of range";
                return false;
            }
        }
        if (!std::isfinite(p.bw1) || !std::isfinite(p.bw2) ||
            !std::isfinite(p.bw3) || !std::isfinite(p.bw4) ||
            p.bw1 <= 0.0f || p.bw2 <= 0.0f || p.bw3 <= 0.0f ||
            p.bw4 <= 0.0f || p.noiseBandwidth <= 0.0f) {
            if (error) *error = "bandwidth must be positive";
            return false;
        }
        if (p.closure < 0.0f || p.closure > 1.0f || p.voiced < 0.0f ||
            p.voiced > 1.0f || p.noise < 0.0f || p.noise > 1.5f ||
            p.burst < 0.0f || p.burst > 1.5f || p.amplitude < 0.0f ||
            p.nasal < 0.0f || p.nasal > 1.0f ||
            p.durationSeconds <= 0.0f) {
            if (error) *error = "acoustic table level/closure out of range";
            return false;
        }
    }
    return true;
}
