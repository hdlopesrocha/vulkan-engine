#ifndef PROCEDURAL_SDF_GLSL
#define PROCEDURAL_SDF_GLSL

// Seamless 3D signed-distance primitive/noise library shared by the true-3D
// procedural material evaluator (ProceduralMaterial3D.glsl) and the GPU
// generator adapter. Materials are built from real 3D primitives (rounded
// boxes, spheres, ellipsoids, capsules, cylinders, hex prisms, tori) placed on
// integer-periodic lattices, so a material is a volumetric field instead of a
// painted 2D pattern. The ray march and shading paths evaluate the composite
// field live; the generator bakes a representative slice plus its cavity/AO
// response into the existing five material arrays as preview/fallback.
//
// Every lattice coordinate used for noise or placement is wrapped by an integer
// period. That makes each material exactly repeatable at the tile edge; the 3D
// noise also varies with depth, which removes the flat "surface pattern" look
// without introducing a seam.
//
// Requires GLSL 460 (uint bit operations and const arrays).


#include "common/ProceduralSdfNoise.glsl"
#include "common/ProceduralSdfPrimitives.glsl"
#include "common/ProceduralSdfExtendedPrimitives.glsl"
#include "common/ProceduralSdfLipschitz.glsl"
#include "common/ProceduralSdfRepeat.glsl"

#endif // PROCEDURAL_SDF_GLSL
