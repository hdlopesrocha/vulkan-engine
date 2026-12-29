#pragma once

#include <string>

#include "src/core/voice/phoneme/EnglishPronunciationPlan.hpp"
#include "src/core/voice/phoneme/SpeechDialect.hpp"

// Facade for the deterministic English text-to-phoneme frontend. No acoustic
// synthesis, playback or audio-device code is performed here.
class EnglishPhonemeEngine {
public:
    static bool analyze(const std::string& text, EnglishPronunciationPlan& out,
                        std::string* error = nullptr);
    static bool analyze(const std::string& text, SpeechDialect dialect,
                        EnglishPronunciationPlan& out,
                        std::string* error = nullptr);
};
