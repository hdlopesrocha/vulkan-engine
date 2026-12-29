#pragma once

#include <string>

#include "src/core/voice/formant/FormantSynthConfig.hpp"
#include "src/core/voice/formant/FormantSynthesisPlan.hpp"
#include "src/core/voice/formant/FormantVoice.hpp"
#include "src/core/voice/phoneme/EnglishPronunciationPlan.hpp"

// Converts the Prompt 02 EnglishPronunciationPlan into a language-neutral
// acoustic FormantSynthesisPlan with initial duration/pitch/amplitude prosody
// fallbacks. This is the producer-side bridge until a dedicated prosody engine
// replaces the fallback; the acoustic synthesizer itself consumes only plans.
class EnglishFormantPlanner {
public:
    static bool build(const EnglishPronunciationPlan& phonemePlan,
                      const FormantVoice& voice,
                      const FormantSynthConfig& config,
                      FormantSynthesisPlan& out,
                      std::string* error = nullptr);

    // Deterministic FNV-1a seed helper exposed for tests/diagnostics.
    static uint32_t seedForText(const std::string& text);
};
