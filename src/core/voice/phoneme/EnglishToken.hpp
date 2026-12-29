#pragma once

#include <cstdint>
#include <string>

#include "src/core/voice/phoneme/SpeechTokenKind.hpp"

// One normalized frontend token. `original` preserves the source slice and
// byte span in the input UTF-8 string; contractions/numbers may expand into
// several word tokens sharing the same source span.
struct EnglishToken {
    std::string original;
    std::string normalized;
    SpeechTokenKind kind = SpeechTokenKind::Word;
    uint32_t beginByte = 0;
    uint32_t endByte = 0;
    uint32_t sentenceIndex = 0;
    bool pronunciationHint = false;

    bool isWordLike() const {
        return kind == SpeechTokenKind::Word ||
               kind == SpeechTokenKind::Contraction ||
               kind == SpeechTokenKind::Possessive ||
               kind == SpeechTokenKind::Number ||
               kind == SpeechTokenKind::Abbreviation ||
               kind == SpeechTokenKind::Clitic;
    }
};
