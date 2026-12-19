#ifndef PROC3_BLOCK_GLSL
#define PROC3_BLOCK_GLSL

#include "Proc3Lattice.glsl"

// Per-cell imperfect block/SDF helper for masonry bricks and tile slabs.
// Shrinks the half extents, shifts the unit inside the existing mortar
// allowance and carves one or two deterministic corner chips with conservative
// sphere cuts. The rounded-box and sphere fields are both 2-Lipschitz in the
// cell-local frame (2x scaled primitives); max() preserves the maximum bound,
// so the existing 2*C recipe bound in ProceduralSdfBounds remains valid. The
// shifted local coordinates are returned for motif/pattern alignment.
float proc3ImperfectBlock(vec3 local, vec3 halfExtent, float bevelR,
                          float hash1, float hash2, float jointWidth,
                          float erosion, out vec3 outLocal) {
    vec3 hs = vec3(hash1, hash2, fract(hash1 * 5.17 + hash2 * 3.31));
    vec3 hb = max(halfExtent * (vec3(0.93) + 0.07 * hs), vec3(0.02));
    vec3 margin = max(vec3(0.47) - (hb + vec3(bevelR)), vec3(0.0));
    vec3 shiftLimit = max(margin - vec3(min(jointWidth * 0.25, 0.015)),
                          vec3(0.0));
    vec3 shift = (vec3(fract(hash1 * 3.7 + 0.13), hash2, hs.z) * 2.0 - 1.0)
                 * shiftLimit;
    vec3 l = local - shift;
    outLocal = l;
    float shape = procSdRoundBox(l, hb, bevelR) * 2.0;

    // Broken / chipped corners as true SDF cuts (not shading noise).
    vec3 cs = vec3(hash1 > 0.5 ? 1.0 : -1.0,
                   hash2 > 0.5 ? 1.0 : -1.0,
                   hs.z > 0.5 ? 1.0 : -1.0);
    vec3 corner = cs * (hb + vec3(bevelR) - vec3(0.012));
    float minHalf = min(hb.x, min(hb.y, hb.z));
    float chipR = (0.020 + 0.055 * hash2 + 0.045 * erosion) *
                  clamp(minHalf * 8.0, 0.25, 1.5);
    float chip = procSdSphere(l - corner, chipR) * 2.0;
    shape = max(shape, -chip);
    if (hash1 > 0.35) {
        vec3 corner2 = vec3(-cs.x, cs.y, -cs.z) *
                       (hb + vec3(bevelR) - vec3(0.012));
        float chip2 = procSdSphere(l - corner2, chipR * 0.68) * 2.0;
        shape = max(shape, -chip2);
    }
    return shape;
}

#endif // PROC3_BLOCK_GLSL
