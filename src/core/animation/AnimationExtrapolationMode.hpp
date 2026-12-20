#pragma once

#include <cstdint>

// Out-of-range evaluation policy for an animation property track.
enum class AnimationExtrapolationMode : uint32_t {
    Hold = 0,
    Linear = 1,
    Loop = 2,
    PingPong = 3
};

const char* animationExtrapolationModeName(AnimationExtrapolationMode mode);
bool animationExtrapolationModeFromName(const char* name,
                                        AnimationExtrapolationMode& out);
