#pragma once

#include <string>

#include "src/core/voice/phoneme/EnglishNormalizedText.hpp"
#include "src/core/voice/phoneme/SpeechDialect.hpp"

// Deterministic English text frontend: validates UTF-8 safely, preserves
// punctuation tokens, expands contractions/possessives/numbers/abbreviations,
// and emits word tokens plus prosodic boundary markers. It performs no
// grapheme-to-phoneme conversion or acoustic work.
class EnglishNormalizer {
public:
    static bool normalize(const std::string& text, EnglishNormalizedText& out,
                          std::string* error = nullptr);
    static bool normalize(const std::string& text, SpeechDialect dialect,
                          EnglishNormalizedText& out,
                          std::string* error = nullptr);
};
