#ifndef PROCEDURAL_TEXTURE_PARAMS_GLSL
#define PROCEDURAL_TEXTURE_PARAMS_GLSL

// std430 mirror of vulkan/ssbo/ProceduralTextureParamsGpu.hpp (192 bytes).
// Bound at set = 0, binding = 0 of the procedural texture compute pipelines.
struct ProceduralTextureParamsGpu {
    uvec4 header;  // x base material, y family, z subtype, w seed
    vec4 colorA;   // rgb primary, w colorVariation
    vec4 colorB;   // rgb secondary, w secondaryMix
    vec4 colorC;   // rgb joint, w jointTint
    vec4 colorD;   // rgb accent, w accentAmount
    vec4 shapeA;   // x patternScale, y patternAspect, z jointWidth, w jointDepth
    vec4 shapeB;   // x detailScale, y warp, z erosion, w bumpAmplitude
    vec4 shapeC;   // x grainScale, y porosity, z crackAmount, w mossAmount
    vec4 shapeD;   // x strataScale, y bevel, z edgeWear, w relief
    vec4 surfaceA; // x roughness, y shininess, z metallic, w wetness
    vec4 surfaceB; // x aoStrength, y microDetail, z roughnessVariation, w glaze
    vec4 extraA;   // x macroScale, y fiberScale, z cellJitter, w hueJitter
};

layout(std430, set = 0, binding = 0) readonly buffer ProceduralTextureParamsBlock {
    ProceduralTextureParamsGpu procTex;
};

#endif // PROCEDURAL_TEXTURE_PARAMS_GLSL
