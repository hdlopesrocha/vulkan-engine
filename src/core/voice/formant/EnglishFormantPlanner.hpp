#pragma once

#include <string>

#include "src/core/voice/formant/FormantSynthConfig.hpp"
#include "src/core/voice/formant/FormantSynthesisPlan.hpp"
#include "src/core/voice/formant/FormantVoice.hpp"
#include "src/core/voice/phoneme/EnglishPronunciationPlan.hpp"
#include "src/core/voice/prosody/ProsodyConfig.hpp"

// Converts the Prompt 02 EnglishPronunciationPlan into a FormantSynthesisPlan
// via the prosody engine (default neutral style or explicit ProsodyConfig).
class EnglishFormantPlanner {
public:
    static bool build(const EnglishPronunciationPlan& phonemePlan,
                      const FormantVoice& voice,
                      const FormantSynthConfig& config,
                      FormantSynthesisPlan& out,
                      std::string* error = nullptr);
    static bool build(const EnglishPronunciationPlan& phonemePlan,
                      const FormantVoice& voice,
                      const FormantSynthConfig& config,
                      const ProsodyConfig& prosodyConfig,
                      FormantSynthesisPlan& out,
                      std::string* error = nullptr);

    // Deterministic FNV-1a seed helper exposed for tests/diagnostics.
    static uint32_t seedForText(const std::string& text);
};
