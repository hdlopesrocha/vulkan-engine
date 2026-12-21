#pragma once
#include <cstdint>

enum class SurfaceEffectMode : uint32_t {
    Visual = 0,     // evaluated after hit resolution in material shading
    Geometric = 1,  // evaluated in every geometric field ray path
};

const char* surfaceEffectModeName(SurfaceEffectMode mode);
SurfaceEffectMode surfaceEffectModeFromName(const char* name);
