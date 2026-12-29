#pragma once

#include <cstddef>
#include <cstdint>

// Stable internal General American English phoneme inventory (ARPAbet symbols,
// 15 vowels + 24 consonants = 39 symbols). IDs are part of the runtime/cache
// contract; append new symbols rather than renumbering existing ones.
enum class EnglishPhoneme : uint16_t {
    AA = 0,
    AE,
    AH,
    AO,
    AW,
    AY,
    EH,
    ER,
    EY,
    IH,
    IY,
    OW,
    OY,
    UH,
    UW,
    P,
    B,
    T,
    D,
    K,
    G,
    CH,
    JH,
    F,
    V,
    TH,
    DH,
    S,
    Z,
    SH,
    ZH,
    HH,
    M,
    N,
    NG,
    L,
    R,
    W,
    Y,
    Count
};

inline constexpr std::size_t kEnglishPhonemeCount =
    static_cast<std::size_t>(EnglishPhoneme::Count);
inline constexpr std::size_t kEnglishVowelCount = 15u;

const char* englishPhonemeKey(EnglishPhoneme phoneme);
bool englishPhonemeFromKey(const char* key, EnglishPhoneme& out);
bool englishPhonemeIsValid(EnglishPhoneme phoneme);
bool englishPhonemeIsVowel(EnglishPhoneme phoneme);
bool englishPhonemeIsConsonant(EnglishPhoneme phoneme);
bool englishPhonemeIsVoiced(EnglishPhoneme phoneme);
