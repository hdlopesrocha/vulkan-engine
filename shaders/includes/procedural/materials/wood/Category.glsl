#ifndef PROC3_CATEGORY_WOOD_GLSL
#define PROC3_CATEGORY_WOOD_GLSL

// wood category material index: selects the per-profile GLSL file by
// base material index (header.x) or, for expanded subtype recipes, by subtype
// (header.z), then runs the category recipe builder.
#include "Recipe.glsl"

void proc3EvaluateWoodCategory(const ProceduralTextureParamsGpu p, vec3 q, vec3 wq, float seed, float rows, float aspect, float jw, float bevel, float erosion, float erg, inout Proc3Fields f) {
    vec4 recipeA = vec4(0.0);
    vec4 recipeB = vec4(0.0);
    vec4 recipeC = vec4(0.0);
    vec4 recipeD = vec4(0.0);
    if (int(p.header.z + 0.5) == 9) {
    #include "Smooth_Wood.glsl"
    } else if (int(p.header.z + 0.5) == 10) {
    #include "Mossy_Wood.glsl"
    } else if (int(p.header.z + 0.5) == 11) {
    #include "Lichen_Wood.glsl"
    } else if (int(p.header.z + 0.5) == 12) {
    #include "Weathered_Roots.glsl"
    } else if (p.header.x == 32u) {
    #include "Wood_015.glsl"
    } else if (p.header.x == 38u) {
    #include "Wood_007.glsl"
    } else if (p.header.x == 42u) {
    #include "Wood_012_Tiles.glsl"
    } else if (p.header.x == 53u) {
    #include "Wood_Planks_009.glsl"
    } else if (p.header.x == 54u) {
    #include "Wood_Planks_008.glsl"
    } else if (p.header.x == 55u) {
    #include "Wood_Planks_010.glsl"
    } else if (p.header.x == 61u) {
    #include "Wood_floor_004.glsl"
    } else if (p.header.x == 62u) {
    #include "Wood_floor_002.glsl"
        }
    proc3BuildWood(p, q, wq, seed, rows, aspect, jw, bevel, erosion, erg, recipeA, recipeB, recipeC, recipeD, f);
}

#endif // PROC3_CATEGORY_WOOD_GLSL
