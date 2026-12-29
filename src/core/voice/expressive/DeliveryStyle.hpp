#pragma once

#include <cstdint>

// Physical/rhetorical delivery styles, independent of emotional intention.
// Conversational is the neutral identity baseline so default configs produce
// unchanged output. Styles modify bounded delivery parameters, not voice
// identity or pronunciation.
enum class DeliveryStyle : uint8_t {
    Conversational = 0,
    Soft,
    WhisperLike,
    Narration,
    Shouting,
    RoboticFlat,
    Count
};

const char* deliveryStyleKey(DeliveryStyle style);
const char* deliveryStyleDisplayName(DeliveryStyle style);
bool deliveryStyleFromKey(const char* key, DeliveryStyle& out);
