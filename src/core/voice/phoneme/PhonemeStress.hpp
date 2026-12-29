#pragma once

#include <cstdint>

// Lexical stress level on a vowel phoneme/syllable. None is unstressed,
// Secondary is secondary stress, Primary is the main lexical stress.
enum class PhonemeStress : uint8_t {
    None = 0,
    Secondary = 1,
    Primary = 2
};

const char* phonemeStressKey(PhonemeStress stress);
bool phonemeStressFromDigit(int digit, PhonemeStress& out);
int phonemeStressToDigit(PhonemeStress stress);
