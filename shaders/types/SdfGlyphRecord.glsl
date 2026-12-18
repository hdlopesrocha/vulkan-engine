#ifndef SDF_GLYPH_RECORD_GLSL
#define SDF_GLYPH_RECORD_GLSL

// Per-glyph atlas record (std430, 48 B). Single definition shared with the
// CPU scene builder: src/geometry/sdf/types/SdfGlyphRecord.hpp — identical layout, names
// and offsets.
// Offset table:
//   atlasRect 0, localBounds 16, params 32.
// Local coordinates are em units relative to the glyph bbox centre; atlasRect
// is the normalized (u0,v0,u1,v1) rectangle, params.x is the signed-distance
// range in em units and params.yz are the tight outline half extents (the
// localBounds rectangle additionally covers the generated distance padding).
struct SdfGlyphRecord {
    vec4 atlasRect;   // offset 0
    vec4 localBounds; // offset 16
    vec4 params;      // offset 32
};

#endif // SDF_GLYPH_RECORD_GLSL
