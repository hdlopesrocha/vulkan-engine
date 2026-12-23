#pragma once

#include <cstdint>

#include <cstddef>

// Coherent hand gesture preset applied to per-digit finger parameters.
enum class HandGesture : uint32_t {
    Open = 0,
    Fist,
    Relaxed,
    Point,
    Pinch,
    Grip,
    Count
};

inline constexpr size_t kHandGestureCount =
    static_cast<size_t>(HandGesture::Count);

const char* handGestureKey(HandGesture gesture);
const char* handGestureDisplayName(HandGesture gesture);
bool handGestureFromKey(const char* key, HandGesture& out);
