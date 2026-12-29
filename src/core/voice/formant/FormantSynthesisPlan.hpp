#pragma once

#include <cstdint>
#include <vector>

#include "src/core/voice/expressive/ExpressiveParams.hpp"
#include "src/core/voice/formant/FormantSegment.hpp"

// Fully scheduled acoustic plan consumed by FormantSynthesizer. Built outside
// the audio callback by EnglishFormantPlanner (phase 3 fallback prosody) or by
// a future prosody engine; immutable while synthesis is active.
struct FormantSynthesisPlan {
    int sampleRate = 48000;
    uint32_t seed = 1u;
    uint64_t totalFrames = 0;
    // Resolved utterance-level expressive delivery targets (neutral default).
    ExpressiveParams expression;
    std::vector<FormantSegment> segments;

    bool valid() const;
    double durationSeconds() const;
};
