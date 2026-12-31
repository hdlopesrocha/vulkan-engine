#ifndef PROC3_CATEGORY_MASONRY_GLSL
#define PROC3_CATEGORY_MASONRY_GLSL

// masonry category material index: selects the per-profile GLSL file by
// base material index (header.x) or, for expanded subtype recipes, by subtype
// (header.z), then runs the category recipe builder.
#include "Recipe.glsl"

void proc3EvaluateMasonryCategory(const ProceduralTextureParamsGpu p, vec3 q, vec3 wq, float seed, float rows, float aspect, float jw, float bevel, float erosion, float erg, inout Proc3Fields f) {
    vec4 recipeA = vec4(0.0);
    vec4 recipeB = vec4(0.0);
    vec4 recipeC = vec4(0.0);
    vec4 recipeD = vec4(0.0);
    const int stadiumProfile = proc3StadiumProfileId(p);
    if (int(p.header.z + 0.5) == 11) {
    #include "Rough_Concrete.glsl"
    } else if (int(p.header.z + 0.5) == 12) {
    #include "Cracked_Concrete.glsl"
    } else if (int(p.header.z + 0.5) == 13) {
    #include "Mortar.glsl"
    } else if (int(p.header.z + 0.5) == 14 && stadiumProfile != 117) {
    #include "Worn_Brick.glsl"
    } else if (int(p.header.z + 0.5) == 15) {
    #include "Weathered_Brick.glsl"
    } else if (p.header.x == 0u) {
    #include "Wall_Stone_010.glsl"
    } else if (p.header.x == 12u) {
    #include "Concrete_Blocks_013.glsl"
    } else if (p.header.x == 14u) {
    #include "Stone_Floor_002.glsl"
    } else if (p.header.x == 46u) {
    #include "Terracotta_Tiles_007.glsl"
    } else if (p.header.x == 51u) {
    #include "Stone_Tiles_003.glsl"
    } else if (p.header.x == 52u) {
    #include "Stone_Floor_003.glsl"
    } else if (p.header.x == 57u) {
    #include "Pavement_Brick_001.glsl"
    } else if (p.header.x == 58u) {
    #include "Portuguese_Floor_001.glsl"
    } else if (p.header.x == 59u) {
    #include "Pavement_005.glsl"
    } else if (p.header.x == 60u || stadiumProfile == 117) {
    #include "Pavement_006.glsl"
    } else if (p.header.x == 75u) {
    #include "Stone_Path_001.glsl"
    } else if (p.header.x == 76u) {
    #include "Stone_Path_002.glsl"
    } else if (p.header.x == 77u) {
    #include "Stone_Path_003.glsl"
    } else if (p.header.x == 89u) {
    #include "Wall_Stone_027.glsl"
    } else if (p.header.x == 101u) {
    #include "Wall_Stone_031.glsl"
    } else if (p.header.x == 103u) {
    #include "Stone_Tiles_004.glsl"
        }
    proc3BuildMasonry(p, q, wq, seed, rows, aspect, jw, bevel, erosion, erg, recipeA, recipeB, recipeC, recipeD, f);
}

#endif // PROC3_CATEGORY_MASONRY_GLSL
