#ifndef SURFACE_EFFECT_STACK_SSBO_GLSL
#define SURFACE_EFFECT_STACK_SSBO_GLSL

// GPU sidecar for the Surface Effects System (set 0 bindings 47/48). These
// records live outside the 320-byte Material SSBO; a stack directory entry is
// indexed by the palette base index (brushBaseIndex) and points into the flat
// layer pool. Visual layers are only consumed by shading; geometric layers are
// also read by the shared octree field evaluator.

struct SurfaceEffectStackGpu {
    uvec4 header;         // x=layerOffset, y=layerCount, z=geometryLayerCount, w=flags
    vec4 geometryBounds;  // x=maxDisplacement, y=lipschitz, z=minWavelength, w=geometryActive
};

struct SurfaceEffectLayerGpu {
    uvec4 info;           // type, mode, seed, flags
    vec4 spatial;         // xyz spatial scale (metres), w frequency
    vec4 params;          // intensity, threshold, edgeWidth, blendAmount
    vec4 direction;       // xyz direction, w variation
    vec4 orientation;     // xyz orientation, w warp
    vec4 maskShape;       // radius, length, width, height
    vec4 maskParams;      // repeat, density, threshold, edge
    vec4 maskExtra;       // variation, warp, lodScale, lodBias
    vec4 sources;         // materialIndex, graphIndex, maskGraphIndex, reserved
    vec4 geometry;        // depth, maxBound, wavelength, lipschitz
    vec4 geometry2;       // smoothness, heightScale, reserved, reserved
    vec4 channelsA;       // albedo, normal, roughness, metallic intensity
    vec4 channelsB;       // ao, height, emissive, wetness intensity
    vec4 coverageA;       // albedo, normal, roughness, metallic coverage
    vec4 coverageB;       // ao, height, emissive, wetness coverage
    vec4 scaleA;          // albedo, normal, roughness, metallic channel scale
    vec4 scaleB;          // ao, height, emissive, wetness channel scale
    uvec4 channelBlend;   // x=enable mask, y=packed 4-bit blend modes, zw reserved
    uvec4 channelMatA;    // albedo, normal, roughness, metallic material override
    uvec4 channelMatB;    // ao, height, emissive, wetness material override
    vec4 tint;            // rgb tint, w reserved
    vec4 emissiveColor;   // rgb emissive colour, w reserved
};

layout(std430, set = 0, binding = 47) readonly buffer SurfaceEffectStacks {
    SurfaceEffectStackGpu surfaceEffectStacks[];
};
layout(std430, set = 0, binding = 48) readonly buffer SurfaceEffectLayers {
    SurfaceEffectLayerGpu surfaceEffectLayers[];
};

#endif // SURFACE_EFFECT_STACK_SSBO_GLSL
