#include "src/core/animation/AnimationExtrapolationMode.hpp"

#include <string_view>

const char* animationExtrapolationModeName(AnimationExtrapolationMode mode) {
    switch (mode) {
        case AnimationExtrapolationMode::Hold: return "hold";
        case AnimationExtrapolationMode::Linear: return "linear";
        case AnimationExtrapolationMode::Loop: return "loop";
        case AnimationExtrapolationMode::PingPong: return "ping_pong";
    }
    return "hold";
}

bool animationExtrapolationModeFromName(const char* name,
                                        AnimationExtrapolationMode& out) {
    if (!name) return false;
    const std::string_view value(name);
    if (value == "hold") { out = AnimationExtrapolationMode::Hold; return true; }
    if (value == "linear") { out = AnimationExtrapolationMode::Linear; return true; }
    if (value == "loop") { out = AnimationExtrapolationMode::Loop; return true; }
    if (value == "ping_pong" || value == "pingpong") {
        out = AnimationExtrapolationMode::PingPong; return true;
    }
    return false;
}
