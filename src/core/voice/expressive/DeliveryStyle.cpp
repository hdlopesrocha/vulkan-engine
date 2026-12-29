#include "src/core/voice/expressive/DeliveryStyle.hpp"

#include <cstring>

const char* deliveryStyleKey(DeliveryStyle style) {
    switch (style) {
        case DeliveryStyle::Conversational: return "conversational";
        case DeliveryStyle::Soft: return "soft";
        case DeliveryStyle::WhisperLike: return "whisper_like";
        case DeliveryStyle::Narration: return "narration";
        case DeliveryStyle::Shouting: return "shouting";
        case DeliveryStyle::RoboticFlat: return "robotic_flat";
        case DeliveryStyle::Count: break;
    }
    return "conversational";
}

const char* deliveryStyleDisplayName(DeliveryStyle style) {
    switch (style) {
        case DeliveryStyle::Conversational: return "Conversational";
        case DeliveryStyle::Soft: return "Soft";
        case DeliveryStyle::WhisperLike: return "Whisper-like";
        case DeliveryStyle::Narration: return "Narration";
        case DeliveryStyle::Shouting: return "Shouting";
        case DeliveryStyle::RoboticFlat: return "Robotic/flat";
        case DeliveryStyle::Count: break;
    }
    return "Conversational";
}

bool deliveryStyleFromKey(const char* key, DeliveryStyle& out) {
    if (!key) return false;
    for (int i = 0; i < static_cast<int>(DeliveryStyle::Count); ++i) {
        const auto style = static_cast<DeliveryStyle>(i);
        if (std::strcmp(key, deliveryStyleKey(style)) == 0) {
            out = style;
            return true;
        }
    }
    return false;
}
