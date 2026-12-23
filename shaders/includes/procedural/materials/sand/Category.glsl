#ifndef PROC3_CATEGORY_SAND_GLSL
#define PROC3_CATEGORY_SAND_GLSL

// sand category material index: selects the per-profile GLSL file by
// base material index (header.x) or, for expanded subtype recipes, by subtype
// (header.z), then runs the category recipe builder.
#include "Recipe.glsl"

void proc3EvaluateSandCategory(const ProceduralTextureParamsGpu p, vec3 q, vec3 wq, float seed, float rows, float aspect, float jw, float bevel, float erosion, float erg, inout Proc3Fields f) {
    vec4 recipeA = vec4(0.0);
    vec4 recipeB = vec4(0.0);
    vec4 recipeC = vec4(0.0);
    vec4 recipeD = vec4(0.0);
    if (int(p.header.z + 0.5) == 5) {
    #include "Desert_Sand.glsl"
    } else if (int(p.header.z + 0.5) == 6) {
    #include "Stony_Sand.glsl"
    } else if (int(p.header.z + 0.5) == 7) {
    #include "Fine_Sediment.glsl"
    } else if (int(p.header.z + 0.5) == 8) {
    #include "Wet_Rippled_Sand.glsl"
    } else if (p.header.x == 8u) {
    #include "Sand_007.glsl"
    } else if (p.header.x == 10u) {
    #include "Sand_002.glsl"
        }
    proc3BuildSand(p, q, wq, seed, rows, aspect, jw, bevel, erosion, erg, recipeA, recipeB, recipeC, recipeD, f);
}

#endif // PROC3_CATEGORY_SAND_GLSL
