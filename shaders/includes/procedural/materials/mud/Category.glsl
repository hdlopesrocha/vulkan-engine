#ifndef PROC3_CATEGORY_MUD_GLSL
#define PROC3_CATEGORY_MUD_GLSL

// mud category material index: selects the per-profile GLSL file by
// base material index (header.x) or, for expanded subtype recipes, by subtype
// (header.z), then runs the category recipe builder.
#include "Recipe.glsl"

void proc3EvaluateMudCategory(const ProceduralTextureParamsGpu p, vec3 q, vec3 wq, float seed, float rows, float aspect, float jw, float bevel, float erosion, float erg, inout Proc3Fields f) {
    vec4 recipeA = vec4(0.0);
    vec4 recipeB = vec4(0.0);
    vec4 recipeC = vec4(0.0);
    vec4 recipeD = vec4(0.0);
    if (int(p.header.z + 0.5) == 5) {
    #include "Compacted_Mud.glsl"
    } else if (int(p.header.z + 0.5) == 6) {
    #include "Loose_Mud.glsl"
    } else if (int(p.header.z + 0.5) == 7) {
    #include "Deep_Cracked_Mud.glsl"
    } else if (int(p.header.z + 0.5) == 8) {
    #include "Organic_Mud.glsl"
    } else if (p.header.x == 48u) {
    #include "Mud_Rocks_001.glsl"
    } else if (p.header.x == 70u) {
    #include "Mud_001.glsl"
        }
    proc3BuildMud(p, q, wq, seed, rows, aspect, jw, bevel, erosion, erg, recipeA, recipeB, recipeC, recipeD, f);
}

#endif // PROC3_CATEGORY_MUD_GLSL
