#pragma once

#include <cstdint>
#include <string>

#include "src/core/voice/expressive/ExpressiveConfig.hpp"
#include "src/core/voice/prosody/ProsodyStyle.hpp"

// Utterance-level prosody controls, separate from voice identity and from
// low-level acoustic parameters. All fields are bounded and sanitized.
struct ProsodyConfig {
    ProsodyStyle style = ProsodyStyle::Neutral;
    float speakingRate = 1.0f;      // [0.5, 2.0] relative to voice baseline
    float pitchRangeScale = 1.0f;   // [0.25, 2.0]
    float intensityScale = 1.0f;    // [0.0, 2.0]
    float pauseScale = 1.0f;        // [0.0, 2.0]
    float emphasis = 0.0f;          // [0.0, 1.0] extra prominence on stress
    ExpressiveConfig expressive;    // emotion/style delivery, neutral default

    void sanitize();
    bool valid(std::string* error = nullptr) const;
};
