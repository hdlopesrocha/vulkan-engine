#pragma once
#include "SurfaceEffectChannelSettings.hpp"

// All eight channel controls of one effect layer. Order matches the GPU
// channel vectors: albedo, normal, roughness, metallic, AO, height, emissive,
// wetness.
struct SurfaceEffectChannels {
    SurfaceEffectChannelSettings albedo;
    SurfaceEffectChannelSettings normal;
    SurfaceEffectChannelSettings roughness;
    SurfaceEffectChannelSettings metallic;
    SurfaceEffectChannelSettings ao;
    SurfaceEffectChannelSettings height;
    SurfaceEffectChannelSettings emissive;
    SurfaceEffectChannelSettings wetness;

    SurfaceEffectChannelSettings& at(int index);
    const SurfaceEffectChannelSettings& at(int index) const;
    void setAllEnabled(bool enabled);
};
