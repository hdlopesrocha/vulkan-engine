#include "src/core/voice/formant/EnglishFormantPlanner.hpp"

#include <cstdint>

#include "src/core/voice/prosody/ProsodyEngine.hpp"

uint32_t EnglishFormantPlanner::seedForText(const std::string& text) {
    uint32_t hash = 2166136261u;
    for (unsigned char c : text) {
        hash ^= c;
        hash *= 16777619u;
    }
    return hash;
}

bool EnglishFormantPlanner::build(const EnglishPronunciationPlan& phonemePlan,
                                  const FormantVoice& voice,
                                  const FormantSynthConfig& config,
                                  FormantSynthesisPlan& out,
                                  std::string* error) {
    ProsodyConfig prosodyConfig;
    return build(phonemePlan, voice, config, prosodyConfig, out, error);
}

bool EnglishFormantPlanner::build(const EnglishPronunciationPlan& phonemePlan,
                                  const FormantVoice& voice,
                                  const FormantSynthConfig& config,
                                  const ProsodyConfig& prosodyConfig,
                                  FormantSynthesisPlan& out,
                                  std::string* error) {
    return ProsodyEngine::buildSynthesisPlan(phonemePlan, voice, config,
                                             prosodyConfig, out, error);
}
