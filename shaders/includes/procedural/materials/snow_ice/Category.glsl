#ifndef PROC3_CATEGORY_SNOW_ICE_GLSL
#define PROC3_CATEGORY_SNOW_ICE_GLSL

// snow_ice category material index: selects the per-profile GLSL file by
// base material index (header.x) or, for expanded subtype recipes, by subtype
// (header.z), then runs the category recipe builder.
#include "Recipe.glsl"

void proc3EvaluateSnowIceCategory(const ProceduralTextureParamsGpu p, vec3 q, vec3 wq, float seed, float rows, float aspect, float jw, float bevel, float erosion, float erg, inout Proc3Fields f) {
    vec4 recipeA = vec4(0.0);
    vec4 recipeB = vec4(0.0);
    vec4 recipeC = vec4(0.0);
    vec4 recipeD = vec4(0.0);
    if (int(p.header.z + 0.5) == 14) {
    #include "Ice.glsl"
    } else if (int(p.header.z + 0.5) == 15) {
    #include "Frozen_Ice.glsl"
    } else if (p.header.x == 9u) {
    #include "Snow_001.glsl"
        }
    proc3BuildGround(p, q, wq, seed, rows, aspect, jw, bevel, erosion, erg, recipeA, recipeB, recipeC, recipeD, f);
}

#endif // PROC3_CATEGORY_SNOW_ICE_GLSL
