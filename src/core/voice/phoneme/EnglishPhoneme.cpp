#include "src/core/voice/phoneme/EnglishPhoneme.hpp"

#include <cstring>

namespace {
constexpr const char* kKeys[kEnglishPhonemeCount] = {
    "AA", "AE", "AH", "AO", "AW", "AY", "EH", "ER", "EY", "IH",
    "IY", "OW", "OY", "UH", "UW", "P",  "B",  "T",  "D",  "K",
    "G",  "CH", "JH", "F",  "V",  "TH", "DH", "S",  "Z",  "SH",
    "ZH", "HH", "M",  "N",  "NG", "L",  "R",  "W",  "Y"};
}  // namespace

const char* englishPhonemeKey(EnglishPhoneme phoneme) {
    const auto index = static_cast<std::size_t>(phoneme);
    return index < kEnglishPhonemeCount ? kKeys[index] : "?";
}

bool englishPhonemeFromKey(const char* key, EnglishPhoneme& out) {
    if (!key) return false;
    for (std::size_t i = 0; i < kEnglishPhonemeCount; ++i) {
        if (std::strcmp(key, kKeys[i]) == 0) {
            out = static_cast<EnglishPhoneme>(i);
            return true;
        }
    }
    return false;
}

bool englishPhonemeIsValid(EnglishPhoneme phoneme) {
    return static_cast<std::size_t>(phoneme) < kEnglishPhonemeCount;
}

bool englishPhonemeIsVowel(EnglishPhoneme phoneme) {
    return static_cast<std::size_t>(phoneme) < kEnglishVowelCount;
}

bool englishPhonemeIsConsonant(EnglishPhoneme phoneme) {
    return englishPhonemeIsValid(phoneme) && !englishPhonemeIsVowel(phoneme);
}

bool englishPhonemeIsVoiced(EnglishPhoneme phoneme) {
    if (englishPhonemeIsVowel(phoneme)) return true;
    switch (phoneme) {
        case EnglishPhoneme::B:
        case EnglishPhoneme::D:
        case EnglishPhoneme::G:
        case EnglishPhoneme::JH:
        case EnglishPhoneme::V:
        case EnglishPhoneme::DH:
        case EnglishPhoneme::Z:
        case EnglishPhoneme::ZH:
        case EnglishPhoneme::M:
        case EnglishPhoneme::N:
        case EnglishPhoneme::NG:
        case EnglishPhoneme::L:
        case EnglishPhoneme::R:
        case EnglishPhoneme::W:
        case EnglishPhoneme::Y:
            return true;
        default:
            return false;
    }
}
