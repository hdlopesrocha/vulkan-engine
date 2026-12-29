#pragma once

#include <cstdint>

#include "src/core/voice/phoneme/PhonemeStress.hpp"

// Prosodic instruction for one phoneme. Timing is in seconds (frames are
// derived at synthesis format); pitch is semitones relative to voice base F0;
// amplitude is an envelope scale. Unvoiced phonemes carry zero pitch and a
// `voiced=false` flag so no voiced F0 signal is implied.
struct ProsodyPhoneme {
    uint32_t phonemeIndex = 0;
    uint16_t symbolId = 0;
    PhonemeStress stress = PhonemeStress::None;
    uint32_t syllableIndex = 0;
    uint32_t wordIndex = 0;
    uint32_t phraseIndex = 0;
    double startSeconds = 0.0;
    double durationSeconds = 0.0;
    float durationScale = 1.0f;
    float stressProminence = 0.0f;
    float pitchStartSemitones = 0.0f;
    float pitchEndSemitones = 0.0f;
    float amplitude = 1.0f;
    bool voiced = true;
    bool wordStart = false;
    bool wordEnd = false;
    bool phraseEnd = false;
    bool sentenceEnd = false;
};
