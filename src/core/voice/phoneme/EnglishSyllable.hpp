#pragma once

#include <cstdint>

#include "src/core/voice/phoneme/PhonemeStress.hpp"

// One syllable within an EnglishWordPronunciation. `startPhoneme` and
// `phonemeCount` index the word's phoneme vector; stress is the vowel stress.
struct EnglishSyllable {
    uint32_t startPhoneme = 0;
    uint32_t phonemeCount = 0;
    PhonemeStress stress = PhonemeStress::None;

    uint32_t endPhoneme() const { return startPhoneme + phonemeCount; }
};
