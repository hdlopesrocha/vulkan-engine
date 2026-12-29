#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/voice/phoneme/EnglishPhoneme.hpp"
#include "src/core/voice/phoneme/EnglishPronunciationSource.hpp"
#include "src/core/voice/phoneme/EnglishSyllable.hpp"
#include "src/core/voice/phoneme/PhonemeStress.hpp"

// Structured pronunciation of one normalized word. `stress` is parallel to
// `phonemes` (None on consonants); `syllables` partitions the phoneme vector.
struct EnglishWordPronunciation {
    std::string word;
    uint32_t tokenIndex = 0;
    uint32_t startPhoneme = 0;
    EnglishPronunciationSource source = EnglishPronunciationSource::RuleG2p;
    bool uncertain = false;
    bool possessiveClitic = false;
    std::vector<EnglishPhoneme> phonemes;
    std::vector<PhonemeStress> stress;
    std::vector<EnglishSyllable> syllables;

    uint32_t stressPattern() const;
};
