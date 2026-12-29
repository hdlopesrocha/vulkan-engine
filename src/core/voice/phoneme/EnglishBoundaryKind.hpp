#pragma once

#include <cstdint>

// Prosodic boundary classes emitted by the English frontend. Sentence types
// are preserved so later prosody stages can choose intonation contours.
enum class EnglishBoundaryKind : uint8_t {
    Word = 0,
    Comma,
    Clause,
    Sentence,
    Question,
    Exclamation,
    Count
};

const char* englishBoundaryKindKey(EnglishBoundaryKind kind);
bool englishBoundaryIsSentence(EnglishBoundaryKind kind);
