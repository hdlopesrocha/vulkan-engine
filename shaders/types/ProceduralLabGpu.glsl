#ifndef PROCEDURAL_LAB_GPU_GLSL
#define PROCEDURAL_LAB_GPU_GLSL

// Pure std430 Procedural Texture Lab composition records. Mirrors
// src/render/gpu/ssbo/ProceduralLabEntryGpu.hpp and ProceduralLabGpuTable.hpp.
#include "ProceduralTextureParamsGpu.glsl"
#include "ProceduralSdfGraphGpu.glsl"

struct ProceduralLabEntryGpu {
    ProceduralTextureParamsGpu params; // 288 B full independent profile
    vec4 coverage; // x normalized relative weight, y mapping scale, z intensity, w softness
    vec4 identity; // x instance id, y base material, z random variation, w enabled
    vec4 region; // x start [0..1], y end [0..1], z region intensity, w region softness
};

struct ProceduralLabGpuTable {
    uvec4 header;            // x active count, y style, z noise algorithm, w seed
    vec4 background;         // rgb background colour, w background coverage
    vec4 backgroundResponse; // x roughness, y metallic, z material coverage, w mapping scale
    vec4 noiseA;             // x noise scale, y frequency, z octaves, w persistence
    vec4 noiseB;             // x domain warp, y cell jitter, z contrast, w transition softness
    vec4 mapping;            // x space (0 world,1 object), y inv object scale, z max relief*Lq bound, w max relief
    vec4 objectInvRotation;  // inverse object quaternion xyzw
    vec4 biome;              // x plane half span, y organic warp amplitude, z flow time (s), w reserved
    ProceduralLabEntryGpu entries[8];
    ProceduralSdfGraphGpu definitionGraphs[113];
    ProceduralSdfGraphGpu entryGraphs[8];
};

#endif // PROCEDURAL_LAB_GPU_GLSL
