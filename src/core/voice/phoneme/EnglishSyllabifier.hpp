#pragma once

#include <vector>

#include "src/core/voice/phoneme/EnglishPhoneme.hpp"
#include "src/core/voice/phoneme/EnglishSyllable.hpp"
#include "src/core/voice/phoneme/PhonemeStress.hpp"

// Deterministic maximal-onset syllabifier over an English phoneme sequence.
// Stress is read from the vowel phoneme stress; syllabification does not invent
// stress or alter phonemes.
class EnglishSyllabifier {
public:
    static void syllabify(const std::vector<EnglishPhoneme>& phonemes,
                          const std::vector<PhonemeStress>& stress,
                          std::vector<EnglishSyllable>& out);
};
