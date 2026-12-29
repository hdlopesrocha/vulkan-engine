#pragma once

#include <cstdint>

// Delivery styles. They modify prosody controls only, never the voice
// identity parameters or pronunciation.
enum class ProsodyStyle : uint8_t {
    Neutral = 0,
    Question,
    Emphatic,
    Calm,
    Excited,
    Count
};

const char* prosodyStyleKey(ProsodyStyle style);
bool prosodyStyleFromKey(const char* key, ProsodyStyle& out);
