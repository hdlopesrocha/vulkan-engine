#ifndef PROC3_CATEGORY_ROCK_GLSL
#define PROC3_CATEGORY_ROCK_GLSL

// rock category material index: selects the per-profile GLSL file by
// base material index (header.x) or, for expanded subtype recipes, by subtype
// (header.z), then runs the category recipe builder.
#include "Recipe.glsl"

void proc3EvaluateRockCategory(const ProceduralTextureParamsGpu p, vec3 q, vec3 wq, float seed, float rows, float aspect, float jw, float bevel, float erosion, float erg, inout Proc3Fields f) {
    vec4 recipeA = vec4(0.0);
    vec4 recipeB = vec4(0.0);
    vec4 recipeC = vec4(0.0);
    vec4 recipeD = vec4(0.0);
    if (int(p.header.z + 0.5) == 10) {
    #include "Marble.glsl"
    } else if (int(p.header.z + 0.5) == 11) {
    #include "Weathered_Rock.glsl"
    } else if (int(p.header.z + 0.5) == 12) {
    #include "Eroded_Rock.glsl"
    } else if (int(p.header.z + 0.5) == 13) {
    #include "Cracked_Rock.glsl"
    } else if (int(p.header.z + 0.5) == 14) {
    #include "Embedded_Pebbles.glsl"
    } else if (int(p.header.z + 0.5) == 15) {
    #include "Mossy_Limestone.glsl"
    } else if (p.header.x == 7u) {
    #include "Rough_rock_021.glsl"
    } else if (p.header.x == 15u) {
    #include "Canyon_Rock_001.glsl"
    } else if (p.header.x == 17u) {
    #include "Rough_rock_006.glsl"
    } else if (p.header.x == 24u) {
    #include "Rough_rock_018.glsl"
    } else if (p.header.x == 25u) {
    #include "Rough_rock_001.glsl"
    } else if (p.header.x == 47u) {
    #include "Ground_Wet_Rocks_001.glsl"
    } else if (p.header.x == 74u) {
    #include "Rock_Moss_001.glsl"
        }
    proc3BuildRock(p, q, wq, seed, rows, aspect, jw, bevel, erosion, erg, recipeA, recipeB, recipeC, recipeD, f);
}

#endif // PROC3_CATEGORY_ROCK_GLSL
