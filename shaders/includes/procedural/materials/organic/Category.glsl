#ifndef PROC3_CATEGORY_ORGANIC_GLSL
#define PROC3_CATEGORY_ORGANIC_GLSL

// organic category material index: selects the per-profile GLSL file by
// base material index (header.x) or, for expanded subtype recipes, by subtype
// (header.z), then runs the category recipe builder.
#include "Recipe.glsl"

void proc3EvaluateOrganicCategory(const ProceduralTextureParamsGpu p, vec3 q, vec3 wq, float seed, float rows, float aspect, float jw, float bevel, float erosion, float erg, inout Proc3Fields f) {
    vec4 recipeA = vec4(0.0);
    vec4 recipeB = vec4(0.0);
    vec4 recipeC = vec4(0.0);
    vec4 recipeD = vec4(0.0);
    if (p.header.x == 4u) {
    #include "Lava_005.glsl"
    } else if (p.header.x == 16u) {
    #include "Sapphire_001.glsl"
    } else if (p.header.x == 18u) {
    #include "Crystal_Metal_001.glsl"
    } else if (p.header.x == 82u) {
    #include "Abstract_Organic_004.glsl"
    } else if (p.header.x == 83u) {
    #include "Abstract_Organic_005.glsl"
    } else if (p.header.x == 84u) {
    #include "Abstract_005.glsl"
    } else if (p.header.x == 85u) {
    #include "Abstract_006.glsl"
    } else if (p.header.x == 86u) {
    #include "Abstract_004.glsl"
    } else if (p.header.x == 87u) {
    #include "Alien_Flesh_002.glsl"
    } else if (p.header.x == 88u) {
    #include "Metal_Alien_001.glsl"
        }
    proc3BuildOrganic(p, q, wq, seed, rows, aspect, jw, bevel, erosion, erg, recipeA, recipeB, recipeC, recipeD, f);
}

#endif // PROC3_CATEGORY_ORGANIC_GLSL
