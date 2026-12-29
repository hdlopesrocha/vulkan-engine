#pragma once

#include <cstdint>

// Language-neutral manner class for phonetic features and future synthesizers.
enum class PhonemeManner : uint8_t {
    Vowel = 0,
    Plosive,
    Affricate,
    Fricative,
    Nasal,
    Liquid,
    Glide,
    Count
};

const char* phonemeMannerKey(PhonemeManner manner);
