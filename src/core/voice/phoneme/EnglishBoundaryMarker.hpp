#pragma once

#include <cstdint>

#include "src/core/voice/phoneme/EnglishBoundaryKind.hpp"

// Boundary/prosody marker tied to token, word and phoneme positions. Pause is
// a nominal baseline hint; later prosody stages scale it by rate/style.
struct EnglishBoundaryMarker {
    EnglishBoundaryKind kind = EnglishBoundaryKind::Word;
    uint32_t tokenIndex = 0;
    uint32_t wordIndex = 0;
    uint32_t phonemeIndex = 0;
    double pauseSeconds = 0.0;
    bool sentenceEnd = false;

    bool isSentenceEnd() const { return sentenceEnd; }
};
