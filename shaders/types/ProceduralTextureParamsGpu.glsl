#ifndef PROCEDURAL_TEXTURE_PARAMS_GPU_GLSL
#define PROCEDURAL_TEXTURE_PARAMS_GPU_GLSL

// Pure std430 procedural material profile record (224 bytes). Mirrors
// vulkan/ssbo/ProceduralTextureParamsGpu.hpp. This header deliberately declares
// no descriptor binding so the same 3D material evaluator can be included by
// the generator compute shaders, the octree raymarcher and the solid shading
// path. The bindings live in shaders/ssbo/ProceduralTextureParams.glsl
// (generator binding 0) and shaders/ssbo/ProceduralMaterialTable.glsl
// (scene binding 45).
struct ProceduralTextureParamsGpu {
    uvec4 header;    // x base material, y family, z subtype, w seed
    vec4 colorA;     // rgb primary, w colorVariation
    vec4 colorB;     // rgb secondary, w secondaryMix
    vec4 colorC;     // rgb joint, w jointTint
    vec4 colorD;     // rgb accent, w accentAmount
    vec4 shapeA;     // x patternScale, y patternAspect, z jointWidth, w jointDepth
    vec4 shapeB;     // x detailScale, y warp, z erosion, w bumpAmplitude
    vec4 shapeC;     // x grainScale, y porosity, z crackAmount, w mossAmount
    vec4 shapeD;     // x strataScale, y bevel, z edgeWear, w relief
    vec4 surfaceA;   // x roughness, y shininess, z metallic, w wetness
    vec4 surfaceB;   // x aoStrength, y microDetail, z roughnessVariation, w glaze
    vec4 extraA;     // x macroScale, y fiberScale, z cellJitter, w hueJitter
    // x primary %, y secondary %, z joint %, w accent % (percentages, 0..100).
    vec4 componentA;
    // x organic mixing [0..1], y 3D SDF relief depth (metres), z reserved,
    // w 3D SDF material enabled (0/1).
    vec4 componentB;
};

#endif // PROCEDURAL_TEXTURE_PARAMS_GPU_GLSL
