#include "src/core/voice/expressive/ExpressiveEmotion.hpp"

#include <cstring>

const char* expressiveEmotionKey(ExpressiveEmotion emotion) {
    switch (emotion) {
        case ExpressiveEmotion::Neutral: return "neutral";
        case ExpressiveEmotion::Happy: return "happy";
        case ExpressiveEmotion::Sad: return "sad";
        case ExpressiveEmotion::Angry: return "angry";
        case ExpressiveEmotion::Curious: return "curious";
        case ExpressiveEmotion::Surprised: return "surprised";
        case ExpressiveEmotion::Confident: return "confident";
        case ExpressiveEmotion::Worried: return "worried";
        case ExpressiveEmotion::Count: break;
    }
    return "neutral";
}

const char* expressiveEmotionDisplayName(ExpressiveEmotion emotion) {
    switch (emotion) {
        case ExpressiveEmotion::Neutral: return "Neutral";
        case ExpressiveEmotion::Happy: return "Happy";
        case ExpressiveEmotion::Sad: return "Sad";
        case ExpressiveEmotion::Angry: return "Angry";
        case ExpressiveEmotion::Curious: return "Curious";
        case ExpressiveEmotion::Surprised: return "Surprised";
        case ExpressiveEmotion::Confident: return "Confident";
        case ExpressiveEmotion::Worried: return "Worried";
        case ExpressiveEmotion::Count: break;
    }
    return "Neutral";
}

bool expressiveEmotionFromKey(const char* key, ExpressiveEmotion& out) {
    if (!key) return false;
    for (int i = 0; i < static_cast<int>(ExpressiveEmotion::Count); ++i) {
        const auto emotion = static_cast<ExpressiveEmotion>(i);
        if (std::strcmp(key, expressiveEmotionKey(emotion)) == 0) {
            out = emotion;
            return true;
        }
    }
    return false;
}
