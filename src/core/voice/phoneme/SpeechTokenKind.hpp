#pragma once

#include <cstdint>

// Token classes produced by the English text frontend. Punctuation and
// unsupported tokens remain in the token stream for diagnostics and boundary
// metadata; they are not silently dropped.
enum class SpeechTokenKind : uint8_t {
    Word = 0,
    Contraction,
    Possessive,
    Number,
    Abbreviation,
    Clitic,
    Punctuation,
    Symbol,
    Unsupported,
    Count
};

const char* speechTokenKindKey(SpeechTokenKind kind);
