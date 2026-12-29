#pragma once

#include <cstdint>

// Emotional/communicative intention presets for expressive delivery. These are
// project-authored engineering presets, not claims of human emotion
// recognition or reproduction. Identity and linguistic prosody stay separate.
enum class ExpressiveEmotion : uint8_t {
    Neutral = 0,
    Happy,
    Sad,
    Angry,
    Curious,
    Surprised,
    Confident,
    Worried,
    Count
};

const char* expressiveEmotionKey(ExpressiveEmotion emotion);
const char* expressiveEmotionDisplayName(ExpressiveEmotion emotion);
bool expressiveEmotionFromKey(const char* key, ExpressiveEmotion& out);
