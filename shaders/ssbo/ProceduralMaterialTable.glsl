#ifndef PROCEDURAL_MATERIAL_TABLE_GLSL
#define PROCEDURAL_MATERIAL_TABLE_GLSL

// Scene-wide procedural material profile table (set 0 binding 45). One
// 224-byte record per source material base index (0..kProceduralTextureBaseCount-1).
// Every procedural brush (MSB set) evaluates the 3D SDF material directly from
// this record during ray marching and shading; the baked texture-array layer
// remains the fallback/preview path for loaded materials and legacy raster
// consumers.
#include "../types/ProceduralTextureParamsGpu.glsl"

layout(std430, set = 0, binding = 45) readonly buffer ProceduralMaterialParamsTable {
    ProceduralTextureParamsGpu proceduralMaterialParams[];
};

#endif // PROCEDURAL_MATERIAL_TABLE_GLSL
