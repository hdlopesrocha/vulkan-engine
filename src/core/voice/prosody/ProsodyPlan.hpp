#pragma once

#include <cstdint>
#include <vector>

#include "src/core/voice/expressive/ExpressiveCues.hpp"
#include "src/core/voice/expressive/ExpressiveParams.hpp"
#include "src/core/voice/prosody/ProsodyConfig.hpp"
#include "src/core/voice/prosody/ProsodyPause.hpp"
#include "src/core/voice/prosody/ProsodyPhoneme.hpp"
#include "src/core/voice/prosody/ProsodyPhrase.hpp"

// Compact prosodic instructions for one utterance. Total timing excludes any
// fixed synthesis lead/tail fades added by the acoustic bridge.
struct ProsodyPlan {
    int sampleRate = 48000;
    uint64_t totalFrames = 0;
    double totalDurationSeconds = 0.0;
    ProsodyConfig config;
    ExpressiveParams expressive;
    ExpressiveCues cues;
    bool cuesApplied = false;
    std::vector<ProsodyPhoneme> phonemes;
    std::vector<ProsodyPause> pauses;
    std::vector<ProsodyPhrase> phrases;

    bool valid() const;
    uint64_t framesAt(int sampleRate) const;
};
