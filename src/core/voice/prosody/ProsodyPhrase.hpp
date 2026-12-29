#pragma once

#include <cstdint>

#include "src/core/voice/prosody/ProsodyContour.hpp"

// One intonational/intermediate phrase: contiguous phoneme range with a
// contour, effective pitch range and declination span.
struct ProsodyPhrase {
    uint32_t firstPhoneme = 0;
    uint32_t phonemeCount = 0;
    uint32_t sentenceIndex = 0;
    double startSeconds = 0.0;
    double durationSeconds = 0.0;
    ProsodyContour contour = ProsodyContour::Statement;
    float pitchRangeSemitones = 0.0f;
    float declinationSemitones = 0.0f;
    bool sentenceEnd = false;
};
