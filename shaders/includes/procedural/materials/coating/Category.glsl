#ifndef PROC3_CATEGORY_COATING_GLSL
#define PROC3_CATEGORY_COATING_GLSL

// coating category material index: selects the per-profile GLSL file by
// base material index (header.x) or, for expanded subtype recipes, by subtype
// (header.z), then runs the category recipe builder.
#include "Recipe.glsl"

void proc3EvaluateCoatingCategory(const ProceduralTextureParamsGpu p, vec3 q, vec3 wq, float seed, float rows, float aspect, float jw, float bevel, float erosion, float erg, inout Proc3Fields f) {
    vec4 recipeA = vec4(0.0);
    vec4 recipeB = vec4(0.0);
    vec4 recipeC = vec4(0.0);
    vec4 recipeD = vec4(0.0);
    const int sub = int(p.header.z + 0.5);
    const int stadiumProfile = proc3StadiumProfileId(p);
    const bool stadiumPaint =
        (stadiumProfile >= 129 && stadiumProfile <= 132) ||
        stadiumProfile == 152;
    const bool stadiumCeiling = stadiumProfile == 153;
    const bool stadiumFloor = stadiumProfile == 151;
    const bool stadiumFabric =
        stadiumProfile == 148 ||
        (stadiumProfile >= 158 && stadiumProfile <= 161);
    const bool stadiumNet = stadiumProfile == 155;
    const bool stadiumSmooth =
        stadiumProfile == 125 || stadiumProfile == 126 ||
        stadiumProfile == 128 ||
        stadiumProfile == 134 || stadiumProfile == 145 ||
        stadiumProfile == 155 ||
        (stadiumProfile >= 158 && stadiumProfile <= 161);
    if (stadiumPaint) {
    #include "Stadium_Paint_Render.glsl"
    } else if (stadiumCeiling) {
    #include "Stadium_Ceiling_Panel.glsl"
    } else if (stadiumFloor) {
    #include "Stadium_Floor_Terrazzo.glsl"
    } else if (stadiumFabric) {
    #include "Stadium_Fabric_Weave.glsl"
    } else if (stadiumNet) {
    #include "Stadium_Net_Fibre.glsl"
    } else if (sub == 9) {
    #include "Rough_Concrete.glsl"
    } else if (sub == 10) {
    #include "Cracked_Concrete.glsl"
    } else if (sub == 11) {
    #include "Mortar.glsl"
    } else if (sub == 12) {
    #include "Worn_Paint.glsl"
    } else if (stadiumSmooth) {
    #include "Stadium_Smooth_Coating.glsl"
    } else if (sub == 3 || p.header.x == 13u) {
    #include "Asphalt_001.glsl"
    } else if (sub == 4 || p.header.x == 6u) {
    #include "Linoleum_Floor_001.glsl"
    } else if (sub == 1 || p.header.x == 90u) {
    #include "Wall_Plaster_001.glsl"
    } else if (p.header.x == 91u) {
    #include "Plaster_Rough_001.glsl"
    } else if (p.header.x == 92u) {
    #include "Plaster_002.glsl"
    } else if (sub == 0 || p.header.x == 93u) {
    #include "Plaster_001.glsl"
        }
    proc3BuildCoating(p, q, wq, seed, rows, aspect, jw, bevel, erosion, erg, recipeA, recipeB, recipeC, recipeD, f);
}

#endif // PROC3_CATEGORY_COATING_GLSL
