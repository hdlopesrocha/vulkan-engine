#pragma once

#include <cstdint>

#include "src/core/voice/phoneme/PhonemeManner.hpp"

// Language-neutral articulatory feature vector for one English phoneme.
// Acoustic synthesis can key on these features without depending on English
// orthography or pronunciation rules.
struct EnglishPhonemeFeatures {
    PhonemeManner manner = PhonemeManner::Vowel;
    bool vowel = false;
    bool consonant = false;
    bool voiced = false;
    bool continuant = false;
    bool sonorant = false;
    bool nasal = false;
    bool lateral = false;
    bool rhotic = false;
    bool strident = false;
    bool labial = false;
    bool coronal = false;
    bool dorsal = false;
    bool glottal = false;
    bool rounded = false;
    bool front = false;
    bool back = false;
    bool high = false;
    bool low = false;
    bool tense = false;
    bool diphthong = false;
};
