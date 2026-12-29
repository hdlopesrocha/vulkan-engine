#pragma once

#include <cstdint>

#include "src/core/voice/formant/FormantPhonemeParams.hpp"

// One scheduled acoustic segment in a FormantSynthesisPlan. It is
// language-neutral apart from `symbolId` (used only for diagnostics/events);
// the acoustic renderer reads only the fields below.
struct FormantSegment {
    uint16_t symbolId = 0;        // EnglishPhoneme numeric id for diagnostics
    uint64_t startFrame = 0;
    uint32_t frameCount = 0;
    FormantPhonemeParams target;
    float pitchStartSemitones = 0.0f;
    float pitchEndSemitones = 0.0f;
    float amplitude = 1.0f;
    bool isSilence = false;
    bool wordStart = false;
    bool sentenceEnd = false;
    float stress = 0.0f;          // 0 none, 0.5 secondary, 1 primary
    // Per-segment transition time scales (1 = config transitionSeconds for
    // formants; 1 = 8 ms amplitude/noise smoothing). Set by coarticulation.
    float formantTransitionScale = 1.0f;
    float noiseTransitionScale = 1.0f;
    // Bounded per-segment weight for expressive voice-quality modulation
    // (set by ExpressiveDeliveryModel; 1 = baseline).
    float expressiveWeight = 1.0f;
};
