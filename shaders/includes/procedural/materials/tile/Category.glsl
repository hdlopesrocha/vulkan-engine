#ifndef PROC3_CATEGORY_TILE_GLSL
#define PROC3_CATEGORY_TILE_GLSL

// tile category material index: selects the per-profile GLSL file by
// base material index (header.x) or, for expanded subtype recipes, by subtype
// (header.z), then runs the category recipe builder.
#include "Recipe.glsl"

void proc3EvaluateTileCategory(const ProceduralTextureParamsGpu p, vec3 q, vec3 wq, float seed, float rows, float aspect, float jw, float bevel, float erosion, float erg, inout Proc3Fields f) {
    vec4 recipeA = vec4(0.0);
    vec4 recipeB = vec4(0.0);
    vec4 recipeC = vec4(0.0);
    vec4 recipeD = vec4(0.0);
    if (int(p.header.z + 0.5) == 13) {
    #include "Glazed_Ceramic.glsl"
    } else if (int(p.header.z + 0.5) == 14) {
    #include "Worn_Ceramic.glsl"
    } else if (p.header.x == 23u) {
    #include "Terracotta_Floor_Tiles_005.glsl"
    } else if (p.header.x == 35u) {
    #include "Stylized_Roof_Tiles_001.glsl"
    } else if (p.header.x == 36u) {
    #include "Roof_Tiles_Terracotta_003.glsl"
    } else if (p.header.x == 37u) {
    #include "Roof_Tiles_Terracota_002.glsl"
    } else if (p.header.x == 39u) {
    #include "Roof_Tiles_Terracotta_005.glsl"
    } else if (p.header.x == 40u) {
    #include "Roof_Tiles_Terracotta_004.glsl"
    } else if (p.header.x == 41u) {
    #include "Terracotta_Tiles_002.glsl"
    } else if (p.header.x == 43u) {
    #include "Terracota_floor_tiles_001.glsl"
    } else if (p.header.x == 44u) {
    #include "Tiles_002.glsl"
    } else if (p.header.x == 45u) {
    #include "Stylized_Roof_Tiles_002.glsl"
    } else if (p.header.x == 78u) {
    #include "Roof_Tiles_Terracotta_007.glsl"
    } else if (p.header.x == 79u) {
    #include "Roof_Tiles_Japanese_001.glsl"
    } else if (p.header.x == 80u) {
    #include "Roof_Tiles_Japanese_002.glsl"
    } else if (p.header.x == 81u) {
    #include "Wood_Roof_Tiles_001.glsl"
    } else if (p.header.x == 100u) {
    #include "Tiles_Stone_006.glsl"
    } else if (p.header.x == 102u) {
    #include "Portuguese_Tiles_006.glsl"
    } else if (p.header.x == 104u) {
    #include "Tiles_028.glsl"
    } else if (p.header.x == 105u) {
    #include "Azulejos_005.glsl"
    } else if (p.header.x == 106u) {
    #include "Tiles_027.glsl"
    } else if (p.header.x == 107u) {
    #include "Tiles_Azulejos_004.glsl"
    } else if (p.header.x == 108u) {
    #include "Tiles_Azulejos_004a.glsl"
    } else if (p.header.x == 109u) {
    #include "Tiles_015.glsl"
    } else if (p.header.x == 110u) {
    #include "Azulejos_003.glsl"
    } else if (p.header.x == 111u) {
    #include "Azulejos_001.glsl"
    } else if (p.header.x == 112u) {
    #include "Azulejos_002.glsl"
        }
    proc3BuildTile(p, q, wq, seed, rows, aspect, jw, bevel, erosion, erg, recipeA, recipeB, recipeC, recipeD, f);
}

#endif // PROC3_CATEGORY_TILE_GLSL
