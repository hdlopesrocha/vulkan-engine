#ifndef PROC3_CATEGORY_BARK_GLSL
#define PROC3_CATEGORY_BARK_GLSL

// bark category material index: selects the per-profile GLSL file by
// base material index (header.x) or, for expanded subtype recipes, by subtype
// (header.z), then runs the category recipe builder.
#include "Recipe.glsl"

void proc3EvaluateBarkCategory(const ProceduralTextureParamsGpu p, vec3 q, vec3 wq, float seed, float rows, float aspect, float jw, float bevel, float erosion, float erg, inout Proc3Fields f) {
    vec4 recipeA = vec4(0.0);
    vec4 recipeB = vec4(0.0);
    vec4 recipeC = vec4(0.0);
    vec4 recipeD = vec4(0.0);
    const int sub = int(p.header.z + 0.5);
    if (sub == 7) {
    #include "Mossy_Bark.glsl"
    } else if (sub == 8) {
    #include "Lichen_Bark.glsl"
    } else if (sub == 9) {
    #include "Root_Bark.glsl"
    } else if (sub == 0 || p.header.x == 29u) {
    #include "Bark_006.glsl"
    } else if (sub == 1 || p.header.x == 11u) {
    #include "Bark_001.glsl"
    } else if (p.header.x == 26u) {
    #include "Bark_003.glsl"
    } else if (p.header.x == 27u) {
    #include "Bark_004.glsl"
    } else if (p.header.x == 28u) {
    #include "Bark_005.glsl"
    } else if (p.header.x == 30u) {
    #include "Bark_006_Grey.glsl"
    } else if (p.header.x == 31u) {
    #include "Bark_Pine_003.glsl"
    } else if (sub == 2 || p.header.x == 34u) {
    #include "Bark_Pine_001.glsl"
    } else if (p.header.x == 33u) {
    #include "Bark_Pine_002.glsl"
        }
    proc3BuildBark(p, q, wq, seed, rows, aspect, jw, bevel, erosion, erg, recipeA, recipeB, recipeC, recipeD, f);
}

#endif // PROC3_CATEGORY_BARK_GLSL
