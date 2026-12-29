#include "src/core/voice/phoneme/PhonemeManner.hpp"

const char* phonemeMannerKey(PhonemeManner manner) {
    switch (manner) {
        case PhonemeManner::Vowel: return "vowel";
        case PhonemeManner::Plosive: return "plosive";
        case PhonemeManner::Affricate: return "affricate";
        case PhonemeManner::Fricative: return "fricative";
        case PhonemeManner::Nasal: return "nasal";
        case PhonemeManner::Liquid: return "liquid";
        case PhonemeManner::Glide: return "glide";
        case PhonemeManner::Count: return "count";
    }
    return "unknown";
}
