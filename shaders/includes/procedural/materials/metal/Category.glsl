#ifndef PROC3_CATEGORY_METAL_GLSL
#define PROC3_CATEGORY_METAL_GLSL

// metal category material index: selects the per-profile GLSL file by
// base material index (header.x) or, for expanded subtype recipes, by subtype
// (header.z), then runs the category recipe builder.
#include "Recipe.glsl"

void proc3EvaluateMetalCategory(const ProceduralTextureParamsGpu p, vec3 q, vec3 wq, float seed, float rows, float aspect, float jw, float bevel, float erosion, float erg, inout Proc3Fields f) {
    vec4 recipeA = vec4(0.0);
    vec4 recipeB = vec4(0.0);
    vec4 recipeC = vec4(0.0);
    vec4 recipeD = vec4(0.0);
    const int sub = int(p.header.z + 0.5);
    const int stadiumProfile = proc3StadiumProfileId(p);
    if (stadiumProfile == 123 || stadiumProfile == 124 || stadiumProfile == 156) {
    #include "Stadium_Brushed_Metal.glsl"
    } else if (stadiumProfile == 133 ||
               (stadiumProfile >= 162 && stadiumProfile <= 166)) {
    #include "Stadium_LED_Module.glsl"
    } else if (stadiumProfile == 127) {
    #include "Stadium_Acrylic_Roof.glsl"
    } else if (sub == 11) {
    #include "Painted_Metal.glsl"
    } else if (sub == 12) {
    #include "Corroded_Metal.glsl"
    } else if (sub == 13) {
    #include "Worn_Metal.glsl"
    } else if (sub == 0 || p.header.x == 99u) {
    #include "Metal_Panels_009.glsl"
    } else if (sub == 1 || p.header.x == 97u) {
    #include "Metal_Plate_011.glsl"
    } else if (p.header.x == 5u) {
    #include "Metal_Pattern_008.glsl"
    } else if (p.header.x == 19u) {
    #include "Sci-fi_Armor_001.glsl"
    } else if (p.header.x == 20u) {
    #include "Greeble_Techno_002.glsl"
    } else if (p.header.x == 56u) {
    #include "Plastic_Mesh_001.glsl"
    } else if (p.header.x == 94u) {
    #include "Sci-fi_Floor_002.glsl"
    } else if (p.header.x == 95u) {
    #include "Sci-fi_Floor_001.glsl"
    } else if (p.header.x == 96u) {
    #include "Metal_Plate_Sci-fi_002.glsl"
    } else if (p.header.x == 98u) {
    #include "Sci-Fi_Wall_014.glsl"
        }
    proc3BuildMetal(p, q, wq, seed, rows, aspect, jw, bevel, erosion, erg, recipeA, recipeB, recipeC, recipeD, f);
}

#endif // PROC3_CATEGORY_METAL_GLSL
