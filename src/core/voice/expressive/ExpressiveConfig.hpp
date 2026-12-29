#pragma once

#include <string>

#include "src/core/voice/expressive/DeliveryStyle.hpp"
#include "src/core/voice/expressive/ExpressiveEmotion.hpp"

// Utterance-level expressive delivery controls, separate from voice identity
// and linguistic prosody. Strength blends each preset continuously toward
// neutral (0 = neutral, 1 = full preset). Punctuation cue inference is optional
// and weak: explicit non-default emotion/style selections always take
// precedence over inferred cues.
struct ExpressiveConfig {
    ExpressiveEmotion emotion = ExpressiveEmotion::Neutral;
    DeliveryStyle style = DeliveryStyle::Conversational;
    float emotionStrength = 1.0f;   // [0, 1]
    float styleStrength = 1.0f;     // [0, 1]
    bool inferFromPunctuation = false;

    void sanitize();
    bool valid(std::string* error = nullptr) const;
    bool isNeutral() const;
    bool hasExplicitSelection() const;
};
