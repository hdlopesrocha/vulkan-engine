#ifndef PROCEDURAL_TEXTURE_PARAMS_GLSL
#define PROCEDURAL_TEXTURE_PARAMS_GLSL

// Generator-side binding of the 288-byte procedural material profile.
// The pure record lives in ../types/ProceduralTextureParamsGpu.glsl so scene
// shaders can include it without colliding with set 0 binding 0 (the scene
// UBO). The generator pipeline binds this single record at its own set 0
// binding 0 (see src/render/gpu/resources/procedural/ProceduralMaterialGenerator.cpp).
#include "../types/ProceduralTextureParamsGpu.glsl"

layout(std430, set = 0, binding = 0) readonly buffer ProceduralTextureParamsBlock {
    ProceduralTextureParamsGpu procTex;
};

#endif // PROCEDURAL_TEXTURE_PARAMS_GLSL
