#pragma once

#include <cstddef>
#include <cstdint>

#include <glm/glm.hpp>

// Flat GPU layer record (set 0 binding 48). 22 x 16 B = 352 B, std430 mirror
// of shaders/ssbo/SurfaceEffectStack.glsl. Indices encode -1 as 0xFFFFFFFF.
struct SurfaceEffectLayerGpu {
    glm::uvec4 info{0u};        // type, mode, seed, flags (mask|blend<<8|geoOp<<12|space<<16|entry<<17)
    glm::vec4 spatial{0.0f};    // xyz spatial scale (metres), w frequency
    glm::vec4 params{0.0f};     // intensity, threshold, edgeWidth, blendAmount
    glm::vec4 direction{0.0f};  // xyz direction, w variation
    glm::vec4 orientation{0.0f};// xyz orientation, w warp
    glm::vec4 maskShape{0.0f};  // radius, length, width, height
    glm::vec4 maskParams{0.0f}; // repeat, density, threshold, edge
    glm::vec4 maskExtra{0.0f};  // variation, warp, lodScale, lodBias
    glm::vec4 sources{0.0f};    // materialIndex, graphIndex, maskGraphIndex, reserved
    glm::vec4 geometry{0.0f};   // depth, maxBound, wavelength, lipschitz
    glm::vec4 geometry2{0.0f};  // smoothness, heightScale, reserved, reserved
    glm::vec4 channelsA{0.0f};  // albedo, normal, roughness, metallic intensity
    glm::vec4 channelsB{0.0f};  // ao, height, emissive, wetness intensity
    glm::vec4 coverageA{1.0f};  // albedo, normal, roughness, metallic coverage
    glm::vec4 coverageB{1.0f};  // ao, height, emissive, wetness coverage
    glm::vec4 scaleA{1.0f};     // albedo, normal, roughness, metallic channel scale
    glm::vec4 scaleB{1.0f};     // ao, height, emissive, wetness channel scale
    glm::uvec4 channelBlend{0u};// x=enable bitmask, y=packed 4-bit blend modes, z/w reserved
    glm::uvec4 channelMatA{0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu};
    glm::uvec4 channelMatB{0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu};
    glm::vec4 tint{1.0f};       // rgb optional tint, w reserved
    glm::vec4 emissiveColor{0.0f}; // rgb emissive colour, w reserved
};
static_assert(sizeof(SurfaceEffectLayerGpu) == 352,
              "SurfaceEffectLayerGpu must match the GLSL std430 layout");
static_assert(offsetof(SurfaceEffectLayerGpu, info) == 0, "info offset");
static_assert(offsetof(SurfaceEffectLayerGpu, spatial) == 16, "spatial offset");
static_assert(offsetof(SurfaceEffectLayerGpu, params) == 32, "params offset");
static_assert(offsetof(SurfaceEffectLayerGpu, direction) == 48, "direction offset");
static_assert(offsetof(SurfaceEffectLayerGpu, orientation) == 64, "orientation offset");
static_assert(offsetof(SurfaceEffectLayerGpu, maskShape) == 80, "maskShape offset");
static_assert(offsetof(SurfaceEffectLayerGpu, maskParams) == 96, "maskParams offset");
static_assert(offsetof(SurfaceEffectLayerGpu, maskExtra) == 112, "maskExtra offset");
static_assert(offsetof(SurfaceEffectLayerGpu, sources) == 128, "sources offset");
static_assert(offsetof(SurfaceEffectLayerGpu, geometry) == 144, "geometry offset");
static_assert(offsetof(SurfaceEffectLayerGpu, geometry2) == 160, "geometry2 offset");
static_assert(offsetof(SurfaceEffectLayerGpu, channelsA) == 176, "channelsA offset");
static_assert(offsetof(SurfaceEffectLayerGpu, channelsB) == 192, "channelsB offset");
static_assert(offsetof(SurfaceEffectLayerGpu, coverageA) == 208, "coverageA offset");
static_assert(offsetof(SurfaceEffectLayerGpu, coverageB) == 224, "coverageB offset");
static_assert(offsetof(SurfaceEffectLayerGpu, scaleA) == 240, "scaleA offset");
static_assert(offsetof(SurfaceEffectLayerGpu, scaleB) == 256, "scaleB offset");
static_assert(offsetof(SurfaceEffectLayerGpu, channelBlend) == 272, "channelBlend offset");
static_assert(offsetof(SurfaceEffectLayerGpu, channelMatA) == 288, "channelMatA offset");
static_assert(offsetof(SurfaceEffectLayerGpu, channelMatB) == 304, "channelMatB offset");
static_assert(offsetof(SurfaceEffectLayerGpu, tint) == 320, "tint offset");
static_assert(offsetof(SurfaceEffectLayerGpu, emissiveColor) == 336, "emissiveColor offset");
