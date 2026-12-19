#pragma once

#include <string_view>

enum class AnimationModifierType {
    Sine = 0,
    Oscillation,
    PerlinNoise,
    Fbm,
    Circular,
    SpringDamping,
    SmoothRandom,
    DeterministicRandom
};

inline const char* animationModifierTypeName(AnimationModifierType type) {
    switch (type) {
        case AnimationModifierType::Sine: return "sine";
        case AnimationModifierType::Oscillation: return "oscillation";
        case AnimationModifierType::PerlinNoise: return "perlin_noise";
        case AnimationModifierType::Fbm: return "fbm";
        case AnimationModifierType::Circular: return "circular";
        case AnimationModifierType::SpringDamping: return "spring_damping";
        case AnimationModifierType::SmoothRandom: return "smooth_random";
        case AnimationModifierType::DeterministicRandom: return "deterministic_random";
    }
    return "sine";
}

inline bool animationModifierTypeFromName(const char* name, AnimationModifierType& out) {
    if (!name) return false;
    const char* names[] = {"sine", "oscillation", "perlin_noise", "fbm",
                           "circular", "spring_damping", "smooth_random",
                           "deterministic_random"};
    for (int i = 0; i < 8; ++i) {
        if (std::string_view(name) == names[i]) {
            out = static_cast<AnimationModifierType>(i);
            return true;
        }
    }
    return false;
}
