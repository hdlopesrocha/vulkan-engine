#pragma once

#include <cstdint>

// Provenance of one word pronunciation.
enum class EnglishPronunciationSource : uint8_t {
    ExceptionLexicon = 0,
    RuleG2p,
    NumberExpansion,
    CliticRule,
    Count
};

const char* englishPronunciationSourceKey(EnglishPronunciationSource source);
