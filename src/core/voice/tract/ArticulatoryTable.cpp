#include "src/core/voice/tract/ArticulatoryTable.hpp"

#include <array>
#include <cstddef>

namespace {

struct Builder {
    ArticulatoryTarget t;
    Builder() { t.sanitize(); }
    Builder& height(float v) { t.tongueHeight = v; return *this; }
    Builder& back(float v) { t.tongueBackness = v; return *this; }
    Builder& tip(float v) { t.tongueTip = v; return *this; }
    Builder& blade(float v) { t.tongueBlade = v; return *this; }
    Builder& round(float r, float p = 0.0f) {
        t.lipRounding = r; t.lipProtrusion = p; return *this;
    }
    Builder& jaw(float v) { t.jawOpen = v; return *this; }
    Builder& velum(float v) { t.velum = v; return *this; }
    Builder& loc(float v) { t.constrictionLocation = v; return *this; }
    Builder& degree(float v) { t.constrictionDegree = v; return *this; }
    Builder& sib(float v) { t.sibilance = v; return *this; }
    Builder& lat(float v) { t.lateral = v; return *this; }
    Builder& rhot(float v) { t.rhotic = v; return *this; }
    ArticulatoryTarget build() const {
        ArticulatoryTarget out = t;
        out.sanitize();
        return out;
    }
};

ArticulatoryTarget vowel(float height, float back, float round, float protrude,
                         float jaw, float rhotic = 0.0f) {
    return Builder().height(height).back(back).round(round, protrude)
        .jaw(jaw).tip(0.45f).blade(0.45f).velum(0.0f)
        .loc(0.50f).degree(0.05f + 0.10f * height)
        .rhot(rhotic).build();
}

ArticulatoryTarget consonant(float height, float back, float tip, float blade,
                             float loc, float degree, float jaw,
                             float round = 0.0f, float protrude = 0.0f,
                             float velum = 0.0f, float sib = 0.0f,
                             float lateral = 0.0f, float rhotic = 0.0f) {
    return Builder().height(height).back(back).tip(tip).blade(blade)
        .round(round, protrude).jaw(jaw).velum(velum).loc(loc)
        .degree(degree).sib(sib).lat(lateral).rhot(rhotic).build();
}

const std::array<ArticulatoryTarget, kEnglishPhonemeCount>& table() {
    static const std::array<ArticulatoryTarget, kEnglishPhonemeCount> kTable = [] {
        std::array<ArticulatoryTarget, kEnglishPhonemeCount> t{};
        auto set = [&](EnglishPhoneme ph, const ArticulatoryTarget& a) {
            t[static_cast<std::size_t>(ph)] = a;
        };
        // Vowels (height 0 low..1 high, backness 0 front..1 back).
        set(EnglishPhoneme::AA, vowel(0.15f, 0.72f, 0.0f, 0.0f, 0.85f));
        set(EnglishPhoneme::AE, vowel(0.35f, 0.34f, 0.0f, 0.0f, 0.75f));
        set(EnglishPhoneme::AH, vowel(0.42f, 0.62f, 0.0f, 0.0f, 0.55f));
        set(EnglishPhoneme::AO, vowel(0.25f, 0.85f, 0.65f, 0.55f, 0.65f));
        set(EnglishPhoneme::AW, vowel(0.20f, 0.75f, 0.20f, 0.10f, 0.80f));
        set(EnglishPhoneme::AY, vowel(0.15f, 0.65f, 0.0f, 0.0f, 0.85f));
        set(EnglishPhoneme::EH, vowel(0.55f, 0.32f, 0.0f, 0.0f, 0.50f));
        set(EnglishPhoneme::ER, vowel(0.45f, 0.48f, 0.25f, 0.15f, 0.30f, 1.0f));
        set(EnglishPhoneme::EY, vowel(0.55f, 0.30f, 0.0f, 0.0f, 0.45f));
        set(EnglishPhoneme::IH, vowel(0.80f, 0.25f, 0.0f, 0.0f, 0.30f));
        set(EnglishPhoneme::IY, vowel(0.95f, 0.10f, 0.0f, 0.0f, 0.20f));
        set(EnglishPhoneme::OW, vowel(0.55f, 0.85f, 0.75f, 0.65f, 0.40f));
        set(EnglishPhoneme::OY, vowel(0.55f, 0.80f, 0.70f, 0.60f, 0.40f));
        set(EnglishPhoneme::UH, vowel(0.60f, 0.80f, 0.65f, 0.55f, 0.35f));
        set(EnglishPhoneme::UW, vowel(0.95f, 0.92f, 1.0f, 0.90f, 0.20f));
        // Plosives: complete oral closure.
        set(EnglishPhoneme::P, consonant(0.15f, 0.50f, 0.30f, 0.35f, 0.98f, 1.0f, 0.05f));
        set(EnglishPhoneme::B, consonant(0.15f, 0.50f, 0.30f, 0.35f, 0.98f, 1.0f, 0.05f));
        set(EnglishPhoneme::T, consonant(0.55f, 0.15f, 0.95f, 0.50f, 0.60f, 1.0f, 0.12f));
        set(EnglishPhoneme::D, consonant(0.55f, 0.15f, 0.95f, 0.50f, 0.60f, 1.0f, 0.12f));
        set(EnglishPhoneme::K, consonant(0.90f, 0.80f, 0.10f, 0.30f, 0.25f, 1.0f, 0.15f));
        set(EnglishPhoneme::G, consonant(0.90f, 0.80f, 0.10f, 0.30f, 0.25f, 1.0f, 0.15f));
        // Affricates: postalveolar closure/release parameterized by same target.
        set(EnglishPhoneme::CH, consonant(0.65f, 0.45f, 0.50f, 0.90f, 0.45f, 0.88f, 0.10f, 0.3f, 0.25f, 0.0f, 1.0f));
        set(EnglishPhoneme::JH, consonant(0.65f, 0.45f, 0.50f, 0.90f, 0.45f, 0.88f, 0.10f, 0.3f, 0.25f, 0.0f, 1.0f));
        // Fricatives.
        set(EnglishPhoneme::F, consonant(0.20f, 0.55f, 0.15f, 0.25f, 0.88f, 0.55f, 0.15f));
        set(EnglishPhoneme::V, consonant(0.20f, 0.55f, 0.15f, 0.25f, 0.88f, 0.55f, 0.15f));
        set(EnglishPhoneme::TH, consonant(0.35f, 0.30f, 0.90f, 0.70f, 0.75f, 0.50f, 0.18f));
        set(EnglishPhoneme::DH, consonant(0.35f, 0.30f, 0.90f, 0.70f, 0.75f, 0.50f, 0.18f));
        set(EnglishPhoneme::S, consonant(0.65f, 0.20f, 0.85f, 0.50f, 0.62f, 0.60f, 0.10f, 0.0f, 0.0f, 0.0f, 1.0f));
        set(EnglishPhoneme::Z, consonant(0.65f, 0.20f, 0.85f, 0.50f, 0.62f, 0.60f, 0.10f, 0.0f, 0.0f, 0.0f, 1.0f));
        set(EnglishPhoneme::SH, consonant(0.65f, 0.45f, 0.55f, 0.90f, 0.45f, 0.58f, 0.10f, 0.30f, 0.25f, 0.0f, 1.0f));
        set(EnglishPhoneme::ZH, consonant(0.65f, 0.45f, 0.55f, 0.90f, 0.45f, 0.58f, 0.10f, 0.30f, 0.25f, 0.0f, 1.0f));
        set(EnglishPhoneme::HH, consonant(0.35f, 0.50f, 0.40f, 0.40f, 0.05f, 0.25f, 0.30f));
        // Nasals: complete oral closure with velum open.
        set(EnglishPhoneme::M, consonant(0.15f, 0.50f, 0.30f, 0.35f, 0.98f, 1.0f, 0.05f, 0.0f, 0.0f, 1.0f));
        set(EnglishPhoneme::N, consonant(0.55f, 0.15f, 0.95f, 0.50f, 0.60f, 1.0f, 0.10f, 0.0f, 0.0f, 1.0f));
        set(EnglishPhoneme::NG, consonant(0.95f, 0.85f, 0.10f, 0.30f, 0.25f, 1.0f, 0.10f, 0.0f, 0.0f, 1.0f));
        // Liquids and glides.
        set(EnglishPhoneme::L, consonant(0.55f, 0.20f, 0.85f, 0.50f, 0.60f, 0.35f, 0.20f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f));
        set(EnglishPhoneme::R, consonant(0.45f, 0.50f, 0.55f, 0.55f, 0.48f, 0.30f, 0.20f, 0.35f, 0.25f, 0.0f, 0.0f, 0.0f, 1.0f));
        set(EnglishPhoneme::W, consonant(0.85f, 0.90f, 0.20f, 0.30f, 0.50f, 0.25f, 0.15f, 0.90f, 0.80f));
        set(EnglishPhoneme::Y, consonant(0.90f, 0.10f, 0.40f, 0.60f, 0.42f, 0.25f, 0.15f));
        return t;
    }();
    return kTable;
}

}  // namespace

ArticulatoryTarget ArticulatoryTable::target(EnglishPhoneme phoneme) {
    const auto index = static_cast<std::size_t>(phoneme);
    if (index >= kEnglishPhonemeCount) return ArticulatoryTarget{};
    return table()[index];
}

bool ArticulatoryTable::isDiphthong(EnglishPhoneme phoneme) {
    return phoneme == EnglishPhoneme::AW || phoneme == EnglishPhoneme::AY ||
           phoneme == EnglishPhoneme::EY || phoneme == EnglishPhoneme::OW ||
           phoneme == EnglishPhoneme::OY;
}

ArticulatoryTarget ArticulatoryTable::diphthongEnd(EnglishPhoneme phoneme) {
    switch (phoneme) {
        case EnglishPhoneme::AW: return target(EnglishPhoneme::UH);
        case EnglishPhoneme::AY: return target(EnglishPhoneme::IH);
        case EnglishPhoneme::EY: return target(EnglishPhoneme::IH);
        case EnglishPhoneme::OW: return target(EnglishPhoneme::UW);
        case EnglishPhoneme::OY: return target(EnglishPhoneme::IH);
        default: return target(phoneme);
    }
}

bool ArticulatoryTable::validate() {
    for (const ArticulatoryTarget& t : table())
        if (!t.valid()) return false;
    return true;
}
