#pragma once

#include "src/core/voice/expressive/ExpressiveCues.hpp"
#include "src/core/voice/phoneme/EnglishPronunciationPlan.hpp"

// Deterministic punctuation cue scanner over the EnglishPronunciationPlan's
// tokens and sentence boundaries. Does not inspect word meaning.
class ExpressiveCueAnalyzer {
public:
    static ExpressiveCues analyze(const EnglishPronunciationPlan& plan);
};
