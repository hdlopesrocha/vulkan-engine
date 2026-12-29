#pragma once

#include <cstdint>

#include "src/core/voice/phoneme/EnglishBoundaryKind.hpp"

// One prosodic pause inserted after `afterPhonemeIndex` phonemes.
struct ProsodyPause {
    uint32_t afterPhonemeIndex = 0;
    double startSeconds = 0.0;
    double durationSeconds = 0.0;
    EnglishBoundaryKind kind = EnglishBoundaryKind::Comma;
    bool sentenceEnd = false;
};
