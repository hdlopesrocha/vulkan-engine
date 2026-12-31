#ifndef PROC3_CATEGORY_GRASS_GLSL
#define PROC3_CATEGORY_GRASS_GLSL

// grass category material index: selects the per-profile GLSL file by
// base material index (header.x) or, for expanded subtype recipes, by subtype
// (header.z), then runs the category recipe builder.
#include "Recipe.glsl"

void proc3EvaluateGrassCategory(const ProceduralTextureParamsGpu p, vec3 q, vec3 wq, float seed, float rows, float aspect, float jw, float bevel, float erosion, float erg, inout Proc3Fields f) {
    vec4 recipeA = vec4(0.0);
    vec4 recipeB = vec4(0.0);
    vec4 recipeC = vec4(0.0);
    vec4 recipeD = vec4(0.0);
    const int sub = int(p.header.z + 0.5);
    if (sub == 5) {
    #include "Wet_Grass.glsl"
    } else if (sub == 6) {
    #include "Root_bound_Turf.glsl"
    } else if (sub == 0 || p.header.x == 3u) {
    #include "Grass_001.glsl"
    } else if (sub == 4 || p.header.x == 22u) {
    #include "Ground_Grass_001.glsl"
    } else if (sub == 1 || p.header.x == 63u) {
    #include "Grass_003.glsl"
    } else if (sub == 2 || p.header.x == 64u) {
    #include "Grass_004.glsl"
    } else if (sub == 3 || p.header.x == 65u) {
    #include "Grass_005.glsl"
        }
    proc3BuildGrass(p, q, wq, seed, rows, aspect, jw, bevel, erosion, erg, recipeA, recipeB, recipeC, recipeD, f);
}

#endif // PROC3_CATEGORY_GRASS_GLSL
