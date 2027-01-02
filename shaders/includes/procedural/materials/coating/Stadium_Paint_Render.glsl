#ifndef PROC3_MAT_COATING_STADIUM_PAINT_RENDER_GLSL
#define PROC3_MAT_COATING_STADIUM_PAINT_RENDER_GLSL

// Dedicated Football Stadium architectural paint / render / painted plaster
// recipe (coating mode 8). Multi-colour paint aliases share base 218 with
// pre-light HSV pigment; this recipe supplies the matte roller-stipple
// substrate instead of a periodic wave or peel pattern.
recipeA = vec4(8.0000f, 0.0350f, 0.0200f, 0.0000f);
recipeB = vec4(0.0000f, 0.0000f, 0.5500f, 0.0600f);
recipeC = vec4(0.0000f, 0.5000f, 0.0200f, 0.0000f);
recipeD = vec4(0.0150f, 1.5000f, 0.0300f, 0.0500f);

#endif
