#include "src/core/character/HandGesture.hpp"

#include <cstring>

const char* handGestureKey(HandGesture gesture) {
    switch (gesture) {
        case HandGesture::Open: return "open";
        case HandGesture::Fist: return "fist";
        case HandGesture::Relaxed: return "relaxed";
        case HandGesture::Point: return "point";
        case HandGesture::Pinch: return "pinch";
        case HandGesture::Grip: return "grip";
        case HandGesture::Count: break;
    }
    return "unknown";
}

const char* handGestureDisplayName(HandGesture gesture) {
    switch (gesture) {
        case HandGesture::Open: return "Open";
        case HandGesture::Fist: return "Fist";
        case HandGesture::Relaxed: return "Relaxed";
        case HandGesture::Point: return "Point";
        case HandGesture::Pinch: return "Pinch";
        case HandGesture::Grip: return "Grip";
        case HandGesture::Count: break;
    }
    return "Unknown";
}

bool handGestureFromKey(const char* key, HandGesture& out) {
    if (!key) return false;
    for (size_t i = 0; i < kHandGestureCount; ++i) {
        const auto gesture = static_cast<HandGesture>(i);
        if (std::strcmp(key, handGestureKey(gesture)) == 0) {
            out = gesture;
            return true;
        }
    }
    return false;
}
