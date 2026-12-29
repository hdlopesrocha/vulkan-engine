#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "src/core/voice/phoneme/EnglishPhoneme.hpp"
#include "src/core/voice/phoneme/PhonemeStress.hpp"

// Small project-authored exception lexicon for irregular or rule-insufficient
// common General American English words. Entries are hand-maintained from
// general English knowledge; no external pronunciation dataset is included.
class EnglishExceptionLexicon {
public:
    static bool lookup(const std::string& word,
                       std::vector<EnglishPhoneme>& phonemes,
                       std::vector<PhonemeStress>& stress);
    static bool contains(const std::string& word);
    static std::size_t size();

    // Parses a space-separated key list such as "DH AH0" or "S T R IY1 T".
    // Vowel keys require a stress digit 0/1/2; consonant digits are rejected.
    static bool parseKeys(const std::string& keys,
                          std::vector<EnglishPhoneme>& phonemes,
                          std::vector<PhonemeStress>& stress);
};
