#ifndef SDF_PRIMITIVE_TYPE_GLSL
#define SDF_PRIMITIVE_TYPE_GLSL

// Primitive ids encoded in SdfDefinition::meta.x.
// CPU twin: src/geometry/sdf/types/SdfPrimitiveType.hpp (SdfPrimitiveType).
#define SDF_PRIM_SPHERE 0u
#define SDF_PRIM_BOX 1u
#define SDF_PRIM_ROUNDED_BOX 2u
#define SDF_PRIM_CAPSULE 3u
#define SDF_PRIM_CYLINDER 4u
#define SDF_PRIM_CONE 5u
#define SDF_PRIM_TORUS 6u
#define SDF_PRIM_PLANE 7u
#define SDF_PRIM_FLAME 8u
#define SDF_PRIM_SMOKE 9u
// 10 was SDF_PRIM_ROCK (removed); the value is retired so the remaining
// primitive IDs stay stable.
// Wind-reactive SDF-repetition grass/flower/small-plant patch.
#define SDF_PRIM_GRASS 11u
// Extruded font glyph: 2D distance sampled from the glyph atlas (set=1
// binding=12) and combined with the local Z slab (SdfDefinition::params0.x =
// half depth). SdfInstance::glyphIdx selects the SdfGlyphRecord.
#define SDF_PRIM_TEXT_GLYPH 12u
// Wind-reactive SDF-repetition leaf cluster (tree crown volume).
#define SDF_PRIM_LEAF_CLUSTER 13u

#endif // SDF_PRIMITIVE_TYPE_GLSL
