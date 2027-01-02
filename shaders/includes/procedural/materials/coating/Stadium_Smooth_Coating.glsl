#ifndef PROC3_MAT_COATING_STADIUM_SMOOTH_COATING_GLSL
#define PROC3_MAT_COATING_STADIUM_SMOOTH_COATING_GLSL

// Procedural material profile: Stadium_Smooth_Coating
// Category: coating
// Continuous low-amplitude manufactured coating used by the dedicated Football
// Stadium glass, polymer, paint, fabric, net, lamp and flower profiles. The
// material-specific microgeometry and optical clamps live in Proc3Stadium.glsl;
// this recipe keeps the base surface free of plaster cracks and aggregate.
recipeA = vec4(0.0000f, 0.0100f, 0.0060f, 0.0000f);
recipeB = vec4(0.0000f, 0.0000f, 0.5500f, 0.0300f);
recipeC = vec4(0.0000f, 0.2200f, 0.0000f, 0.1500f);
recipeD = vec4(0.0000f, 1.0000f, 0.0100f, 0.0300f);

#endif // PROC3_MAT_COATING_STADIUM_SMOOTH_COATING_GLSL
