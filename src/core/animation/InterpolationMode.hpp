#pragma once

#include <string_view>

// Segment interpolation modes. Inherit is a keyframe-only sentinel meaning
// "use the track's defaultInterpolation"; it is never evaluated directly.
enum class InterpolationMode {
    Constant = 0,
    Linear,
    Smoothstep,
    EaseIn,
    EaseOut,
    EaseInOut,
    CubicBezier,
    Hermite,
    CatmullRom,
    Inherit
};

inline const char* interpolationModeName(InterpolationMode mode) {
    switch (mode) {
        case InterpolationMode::Constant: return "constant";
        case InterpolationMode::Linear: return "linear";
        case InterpolationMode::Smoothstep: return "smoothstep";
        case InterpolationMode::EaseIn: return "ease_in";
        case InterpolationMode::EaseOut: return "ease_out";
        case InterpolationMode::EaseInOut: return "ease_in_out";
        case InterpolationMode::CubicBezier: return "cubic_bezier";
        case InterpolationMode::Hermite: return "hermite";
        case InterpolationMode::CatmullRom: return "catmull_rom";
        case InterpolationMode::Inherit: return "inherit";
    }
    return "linear";
}

inline bool interpolationModeFromName(const char* name, InterpolationMode& out) {
    if (!name) return false;
    const char* names[] = {"constant", "linear", "smoothstep", "ease_in",
                           "ease_out", "ease_in_out", "cubic_bezier", "hermite",
                           "catmull_rom", "inherit"};
    for (int i = 0; i < 10; ++i) {
        if (std::string_view(name) == names[i]) {
            out = static_cast<InterpolationMode>(i);
            return true;
        }
    }
    return false;
}
