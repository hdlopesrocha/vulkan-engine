#pragma once

#include <cstdint>

// How a material group decides which of its textures is visibly on top.
// Noise uses the authored mask; Bump samples the height/bump maps and favours
// the contribution whose adjusted height is higher.
enum class MixerBlendMode : uint32_t {
    Noise = 0,
    Bump = 1,
};

constexpr const char* mixerBlendModeName(MixerBlendMode mode) {
    return mode == MixerBlendMode::Bump ? "Bump height" : "Noise";
}
