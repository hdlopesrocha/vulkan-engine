#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/voice/diagnostics/SpeechAnalysis.hpp"
#include "src/core/voice/formant/FormantSynthesisPlan.hpp"

// Offline objective diagnostics over synthesized PCM and scheduled plans.
// Performs bounded deterministic analysis; not intended for the audio callback.
class SpeechAnalyzer {
public:
    static SpeechAnalysis analyzePcm(const std::vector<float>& pcm,
                                     int sampleRate,
                                     uint32_t blockFrames = 0u);
    static SpeechAnalysis analyzePlan(const FormantSynthesisPlan& plan);
    static std::string describe(const SpeechAnalysis& analysis);
};
