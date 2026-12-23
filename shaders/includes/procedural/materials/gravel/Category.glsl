#ifndef PROC3_CATEGORY_GRAVEL_GLSL
#define PROC3_CATEGORY_GRAVEL_GLSL

// gravel category material index: selects the per-profile GLSL file by
// base material index (header.x) or, for expanded subtype recipes, by subtype
// (header.z), then runs the category recipe builder.
#include "Recipe.glsl"

void proc3EvaluateGravelCategory(const ProceduralTextureParamsGpu p, vec3 q, vec3 wq, float seed, float rows, float aspect, float jw, float bevel, float erosion, float erg, inout Proc3Fields f) {
    vec4 recipeA = vec4(0.0);
    vec4 recipeB = vec4(0.0);
    vec4 recipeC = vec4(0.0);
    vec4 recipeD = vec4(0.0);
    if (int(p.header.z + 0.5) == 5) {
    #include "Stony_Sediment.glsl"
    } else if (int(p.header.z + 0.5) == 6) {
    #include "Wet_Gravel.glsl"
    } else if (int(p.header.z + 0.5) == 7) {
    #include "Loose_Stones.glsl"
    } else if (p.header.x == 49u) {
    #include "Pebbles_005.glsl"
    } else if (p.header.x == 50u) {
    #include "Pebbles_006.glsl"
    } else if (p.header.x == 72u) {
    #include "Ground_Wet_Pebbles_001.glsl"
        }
    proc3BuildGravel(p, q, wq, seed, rows, aspect, jw, bevel, erosion, erg, recipeA, recipeB, recipeC, recipeD, f);
}

#endif // PROC3_CATEGORY_GRAVEL_GLSL
