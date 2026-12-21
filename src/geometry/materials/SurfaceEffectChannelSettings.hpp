#pragma once
#include "SurfaceEffectBlendMode.hpp"

// One independently controlled PBR output channel of a surface effect layer.
struct SurfaceEffectChannelSettings {
    bool enabled = false;
    float intensity = 1.0f;
    SurfaceEffectBlendMode blendMode = SurfaceEffectBlendMode::Normal;
    float coverage = 1.0f;
    float scale = 1.0f;
    int materialIndex = -1; // >= 0 overrides this layer's source material
};
