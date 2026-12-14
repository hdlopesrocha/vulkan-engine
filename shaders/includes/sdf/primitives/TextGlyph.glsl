#ifndef SDF_PRIMITIVE_TEXT_GLYPH_GLSL
#define SDF_PRIMITIVE_TEXT_GLYPH_GLSL

// Extruded font glyph. Unlike the other primitives this one needs the glyph
// atlas sampler and the per-glyph record, so it is not part of
// sdfPrimitive()'s (p, p0, p1) dispatcher. SdfRenderer.frag calls it directly
// from sdfEvalInstance() for SDF_PRIM_TEXT_GLYPH.
//
// p is the glyph-local point (em units, relative to the glyph bbox centre),
// halfDepth is SdfDefinition::params0.x (local extrusion half thickness), and
// rec.localBounds maps p.xy onto rec.atlasRect. axisScale is the SdfModel
// local->world scale (X = radiusScale, Y = heightScale, Z = radiusScale), so
// the returned value is a world-unit distance: the X/Y 2D term uses the
// conservative min axis while the Z slab uses its exact axis. This avoids the
// generic evaluator's single min-scale multiply, which would over/under-report
// one of the two terms for a horizontally stretched text object.
#include "../../../types/SdfGlyphRecord.glsl"

float sdTextGlyph(vec3 p, SdfGlyphRecord rec, float halfDepth,
                  vec3 axisScale, sampler2D atlas) {
    vec2 span = max(rec.localBounds.zw - rec.localBounds.xy, vec2(1e-6));
    vec2 local = clamp((p.xy - rec.localBounds.xy) / span, vec2(0.0), vec2(1.0));
    vec2 uv = mix(rec.atlasRect.xy, rec.atlasRect.zw, local);
    // Explicit LOD: the march is divergent, so implicit derivatives would be
    // undefined. The atlas has one mip level.
    // R16_UNORM stores 0.5 - d/(2*range): 0.5 is the surface.
    float d2 = (0.5 - textureLod(atlas, uv, 0.0).r) * 2.0 * max(rec.params.x, 1e-6);
    float dz = abs(p.z) - max(halfDepth, 0.0);
    d2 *= min(axisScale.x, axisScale.y);
    dz *= axisScale.z;
    float outside = max(max(d2, dz), 0.0);
    float inside = min(max(d2, dz), 0.0);
    return outside + inside;
}

#endif // SDF_PRIMITIVE_TEXT_GLYPH_GLSL
