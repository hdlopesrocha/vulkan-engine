#pragma once

#include <string>

#include "src/core/voice/formant/FormantSynthConfig.hpp"
#include "src/core/voice/formant/FormantSynthesisPlan.hpp"
#include "src/core/voice/formant/FormantVoice.hpp"
#include "src/core/voice/phoneme/EnglishPronunciationPlan.hpp"
#include "src/core/voice/prosody/ProsodyConfig.hpp"
#include "src/core/voice/prosody/ProsodyPlan.hpp"

// Rule-based General American English prosody engine. It consumes the phoneme
// frontend plan and voice range/rate controls, produces compact prosodic
// instructions (duration/pitch/intensity/pauses/phrases), and converts them
// into a FormantSynthesisPlan for the streaming acoustic synthesizer.
class ProsodyEngine {
public:
    static bool build(const EnglishPronunciationPlan& phonemePlan,
                      const FormantVoice& voice,
                      const ProsodyConfig& config,
                      ProsodyPlan& out,
                      std::string* error = nullptr);
    static bool build(const EnglishPronunciationPlan& phonemePlan,
                      const FormantVoice& voice,
                      ProsodyPlan& out,
                      std::string* error = nullptr);

    static bool applyToFormantPlan(const ProsodyPlan& prosody,
                                   const EnglishPronunciationPlan& phonemePlan,
                                   const FormantVoice& voice,
                                   const FormantSynthConfig& synthConfig,
                                   FormantSynthesisPlan& out,
                                   std::string* error = nullptr);

    static bool buildSynthesisPlan(const EnglishPronunciationPlan& phonemePlan,
                                   const FormantVoice& voice,
                                   const FormantSynthConfig& synthConfig,
                                   const ProsodyConfig& config,
                                   FormantSynthesisPlan& out,
                                   std::string* error = nullptr);

    static std::string describePlan(const ProsodyPlan& plan);
};
