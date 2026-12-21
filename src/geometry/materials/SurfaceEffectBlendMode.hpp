#pragma once
#include <cstdint>

enum class SurfaceEffectBlendMode : uint32_t {
    Normal = 0,
    Multiply = 1,
    Add = 2,
    Overlay = 3,
    Screen = 4,
    Replace = 5,
    MaskedMaterial = 6,
    Count = 7,
};

inline constexpr uint32_t kSurfaceEffectBlendModeCount =
    static_cast<uint32_t>(SurfaceEffectBlendMode::Count);

const char* surfaceEffectBlendModeName(SurfaceEffectBlendMode mode);
SurfaceEffectBlendMode surfaceEffectBlendModeFromName(const char* name);
