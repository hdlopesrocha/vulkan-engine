#ifndef PROC3_CATEGORY_GROUND_GLSL
#define PROC3_CATEGORY_GROUND_GLSL

// ground category material index: selects per-profile GLSL files by base
// material index or expanded subtype; snow/ice subtypes delegate to the
// snow_ice category index.
#include "Recipe.glsl"
#include "../snow_ice/Category.glsl"

void proc3EvaluateGroundCategory(const ProceduralTextureParamsGpu p, vec3 q, vec3 wq, float seed, float rows, float aspect, float jw, float bevel, float erosion, float erg, inout Proc3Fields f) {
    const int sub = int(p.header.z + 0.5);
    if (sub == 5 || sub == 14 || sub == 15 || p.header.x == 9u) {
        proc3EvaluateSnowIceCategory(p, q, wq, seed, rows, aspect, jw, bevel, erosion, erg, f);
        return;
    }
    vec4 recipeA = vec4(0.0);
    vec4 recipeB = vec4(0.0);
    vec4 recipeC = vec4(0.0);
    vec4 recipeD = vec4(0.0);
    if (sub == 8) {
    #include "Compacted_Soil.glsl"
    } else if (sub == 9) {
    #include "Loose_Soil.glsl"
    } else if (sub == 10) {
    #include "Sandy_Soil.glsl"
    } else if (sub == 11) {
    #include "Stony_Soil.glsl"
    } else if (sub == 12) {
    #include "Organic_Debris.glsl"
    } else if (sub == 13) {
    #include "Roots.glsl"
    } else if (p.header.x == 1u) {
    #include "Ground_Dirt_007.glsl"
    } else if (p.header.x == 2u) {
    #include "Dead_leaves_001.glsl"
    } else if (p.header.x == 21u) {
    #include "Ground_Dirt_008.glsl"
    } else if (p.header.x == 66u) {
    #include "Dirt_006.glsl"
    } else if (p.header.x == 67u) {
    #include "Forest_Floor_004.glsl"
    } else if (p.header.x == 68u) {
    #include "Ground_Forest_002.glsl"
    } else if (p.header.x == 69u) {
    #include "Ground_Forest_003.glsl"
    } else if (p.header.x == 71u) {
    #include "Ground_Wet_002.glsl"
    } else if (p.header.x == 73u) {
    #include "Ground_Wet_003.glsl"
        }
    proc3BuildGround(p, q, wq, seed, rows, aspect, jw, bevel, erosion, erg, recipeA, recipeB, recipeC, recipeD, f);
}

#endif // PROC3_CATEGORY_GROUND_GLSL
