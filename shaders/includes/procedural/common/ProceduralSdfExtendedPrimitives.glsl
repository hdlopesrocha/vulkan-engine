#ifndef PROCEDURAL_SDF_PROCEDURALSDFEXTENDEDPRIMITIVES_GLSL
#define PROCEDURAL_SDF_PROCEDURALSDFEXTENDEDPRIMITIVES_GLSL

// Extended conservative SDF primitives, repetition primitives and layer helpers.
#include "ProceduralSdfPrimitives.glsl"
// ─────────────────────────────────────────────────────────────────────────────
// Universal SDF primitive extensions (all operate in the caller's consistent
// src/render/scene/world/tile units; non-exact helpers return conservative or distance-correct
// bounds and must be paired with procLipschitzByWarp when warped).
// ─────────────────────────────────────────────────────────────────────────────

float proc3WaveStatic(vec3 q, vec3 freq, float seed);
vec3 procLipWavePartial(vec3 freq);
float procLipWaveScaled(vec3 freq, vec3 scale);
float procLipWave3(vec3 freq);
float procLipWave1(float f);
float procLipWaveStatic(vec3 freq);

float procSdBox(vec3 p, vec3 b) {
    const vec3 q = abs(p) - b;
    return length(max(q, vec3(0.0))) + min(max(q.x, max(q.y, q.z)), 0.0);
}

float procSdRoundedBox(vec3 p, vec3 b, float r) {
    return procSdRoundBox(p, b, max(r, 0.0));
}

// Tapered capsule / rounded cone from a (radius ra) to b (radius rb).
float procSdTaperedCapsule(vec3 p, vec3 a, vec3 b, float ra, float rb) {
    const vec3 ba = b - a;
    const float l2 = max(dot(ba, ba), 1.0e-8);
    const float h = clamp(dot(p - a, ba) / l2, 0.0, 1.0);
    const float r = mix(ra, rb, h);
    return length(p - (a + ba * h)) - r;
}

// Conservative Lipschitz bound of procSdTaperedCapsule w.r.t. p:
// f = |p-q(h)| - r(h), q' = ba/|ba|, r' = (rb-ra)/|ba|; the tangential
// projection has norm <= 1 and the radius slope adds |rb-ra|/|ba|.
float procLipTaperedCapsule(vec3 a, vec3 b, float ra, float rb) {
    const float len = max(length(b - a), 1.0e-6);
    return 1.0 + abs(rb - ra) / len;
}

// Capped cone/truncated cone along Y. r1 = bottom radius, r2 = top radius.
float procSdTruncatedCone(vec3 p, float h, float r1, float r2) {
    const float rr = max(r2, r1);
    const vec2 q = vec2(length(p.xz), p.y);
    const vec2 k1 = vec2(r2, h);
    const vec2 k2 = vec2(r2 - r1, 2.0 * h);
    const vec2 ca = vec2(q.x - min(q.x, (q.y < 0.0) ? r1 : r2),
                         abs(q.y) - h);
    const vec2 cb = q - k1 + k2 * clamp(dot(k1 - q, k2) / max(dot(k2, k2), 1.0e-8),
                                        0.0, 1.0);
    const float s = (cb.x < 0.0 && ca.y < 0.0) ? -1.0 : 1.0;
    return s * sqrt(min(dot(ca, ca), dot(cb, cb)));
}

float procSdCone(vec3 p, float h, float r) {
    return procSdTruncatedCone(p, h, max(r, 0.0), 0.0);
}

// Regular n-gon prism: sides in [3,12], radius = circumradius, half-height h.
// Signed distance to the convex polygon as the maximum of its edge half-planes.
// Folding the polar angle into the nearest edge-normal sector is an isometry,
// so len(p)*cos(folded) - radius*cos(pi/n) equals that maximum, is continuous
// across sector boundaries and is 1-Lipschitz (piecewise unit-normal linear).
float procSdRegularPolygon2(vec2 p, int sides, float radius) {
    const float n = clamp(float(sides), 3.0, 12.0);
    const float an = 3.14159265 / n;
    const float apothem = radius * cos(an);
    const float len = length(p);
    if (len < 1.0e-7) return -apothem;
    const float ang = atan(p.y, p.x);
    const float sector = floor((ang + an) / (2.0 * an));
    const float folded = ang - sector * (2.0 * an);
    return len * cos(folded) - apothem;
}

float procSdRegularPolygonPrism(vec3 p, int sides, float radius, float h) {
    return max(procSdRegularPolygon2(p.xy, sides, radius), abs(p.z) - h);
}

// Rounded irregular pebble: ellipsoid eroded by angularity and deformed by a
// deterministic 3D wave. `angular` [0,1] blends ellipsoid -> rounded box;
// `warp` adds organic surface irregularity.
float procSdRoundedPebble(vec3 p, vec3 radii, float angular, float warp,
                          float seed) {
    const vec3 r = max(radii, vec3(1.0e-4));
    const vec3 q = p / r;
    const float ell = length(q) - 1.0;
    float value;
    if (angular > 0.0) {
        const vec3 b = max(vec3(1.0) - vec3(0.18 + 0.28 * clamp(angular, 0.0, 1.0)),
                           vec3(0.15));
        const float box = procSdRoundBox(q, b, 0.25);
        value = mix(ell, box * 0.85, clamp(angular, 0.0, 1.0));
    } else {
        value = ell;
    }
    const float n = proc3WaveStatic(p * 3.0, vec3(3.0), seed);
    value += n * warp * 0.12;
    return value * min(r.x, min(r.y, r.z));
}

// Faceted crystal: intersection of a regular prism and tilted facet planes.
float procSdCrystal(vec3 p, float radius, float halfHeight, int sides,
                    float facetTilt, float seed) {
    const float prism = procSdRegularPolygonPrism(p, sides, radius, halfHeight);
    const vec3 d = abs(p) / max(vec3(radius, halfHeight, radius), vec3(1.0e-4));
    const float diag = (d.x + d.y * 1.05 + d.z) * 0.57735027 -
                       (0.90 + 0.06 * sin(seed * 7.1));
    const float tilt = facetTilt * (p.x * 0.3 - p.z * 0.25);
    return max(prism * 0.85, max(diag, abs(p.y + tilt) - halfHeight * 0.92) *
                                  min(radius, halfHeight)) *
           (1.0 + 0.0 * seed);
}

// Conservative Lipschitz bound of procSdCurvedBlade w.r.t. p (min of two
// tapered capsules preserves the max of their bounds).
float procLipCurvedBlade(vec3 root, vec3 lean, float length, float width,
                         float taper) {
    const vec3 mid = root + lean * (length * 0.5) +
                     vec3(0.0, length * 0.5, 0.0);
    const vec3 tip = root + lean * length + vec3(0.0, length, 0.0);
    const float rMid = mix(width, width * taper, 0.5);
    return max(procLipTaperedCapsule(root, mid, width, rMid),
               procLipTaperedCapsule(mid, tip, rMid, width * taper));
}

// Thin curved grass blade: a 3-segment tapered capsule chain bending along
// `lean` with a root at `root`, length, base/tip thickness.
float procSdCurvedBlade(vec3 p, vec3 root, vec3 lean, float length,
                        float width, float taper) {
    const vec3 mid = root + lean * (length * 0.5) +
                     vec3(0.0, length * 0.5, 0.0);
    const vec3 tip = root + lean * length + vec3(0.0, length, 0.0);
    const float d1 = procSdTaperedCapsule(p, root, mid, width,
                                          mix(width, width * taper, 0.5));
    const float d2 = procSdTaperedCapsule(p, mid, tip,
                                          mix(width, width * taper, 0.5),
                                          width * taper);
    return min(d1, d2);
}

// Fractured/chipped solid: box/ellipsoid intersected with cell facet planes
// and chipped by a periodic wave. `facet` in [0,1] controls facet count/sharpness.
float procSdFracturedSolid(vec3 p, vec3 halfExtents, float facet, float seed) {
    const float body = procSdRoundBox(p, halfExtents,
                                      min(halfExtents.x,
                                          min(halfExtents.y, halfExtents.z)) * 0.18);
    const vec3 an = abs(p) / max(halfExtents, vec3(1.0e-4));
    const float planes = max(max(an.x, an.y), an.z) - (0.88 - 0.08 * facet);
    const float diag = (an.x + an.y + an.z) * 0.57735027 -
                       (0.94 - 0.10 * facet);
    const float cut = max(planes, diag) * min(halfExtents.x,
                                              min(halfExtents.y, halfExtents.z));
    const float chip = proc3WaveStatic(p * 4.0, vec3(4.0), seed) *
                       facet * 0.06 *
                       min(halfExtents.x, min(halfExtents.y, halfExtents.z));
    return max(body, cut) + chip;
}

// Conservative Lipschitz bound of procSdRoundedPebble w.r.t. p:
// (length(p/r)-1)*r_min and roundbox(q)*0.85 mixed by a constant angular weight
// have bound <= 1; the additive 0.12*warp*proc3WaveStatic(p*3,3,seed) term
// contributes 0.12*warp*r_min*3*L_wave(3,3,3).
float procLipRoundedPebble(vec3 radii, float warp) {
    const vec3 r = max(radii, vec3(1.0e-4));
    const float rmin = min(r.x, min(r.y, r.z));
    return 1.0 + 0.12 * abs(warp) * rmin * 3.0 *
           procLipWave3(vec3(3.0));
}

// Conservative Lipschitz bound of procSdCrystal w.r.t. p. Uses the folded
// regular-polygon prism (bound 1), diagonal plane gradient bound and tilt.
float procLipCrystal(float radius, float halfHeight, float facetTilt) {
    const float rr = max(radius, 1.0e-4);
    const float hh = max(halfHeight, 1.0e-4);
    const float rmin = min(rr, hh);
    const float ldiag = 0.57735027 *
        sqrt(2.0 / (rr * rr) + 1.1025 / (hh * hh));
    const float tilt = facetTilt;
    const float ltilt = sqrt(1.0 + tilt * tilt * 0.1525);
    return max(0.85, rmin * max(ldiag, ltilt));
}

// Conservative Lipschitz bound of procSdFracturedSolid w.r.t. p.
float procLipFracturedSolid(vec3 halfExtents, float facet) {
    const vec3 h = max(halfExtents, vec3(1.0e-4));
    const float hmin = min(h.x, min(h.y, h.z));
    const float waveLip = 4.0 * procLipWaveStatic(vec3(4.0));
    return 1.0 + abs(facet) * 0.06 * hmin * waveLip;
}

// Organic bulge / shell of an ellipsoid with thickness t (negative inside the
// shell wall, positive outside; t > 0 makes a hollow shell around the solid).
float procSdOrganicShell(vec3 p, vec3 radii, float thickness) {
    const float d = procSdEllipsoid(p, radii);
    return abs(d) - max(thickness, 1.0e-4) * 0.5;
}

// Bounded coating/snow/water layer shell around any negative-inside SDF:
//   dShell = max(-dBase, dBase - thickness)
// Negative inside the layer volume on the positive (outside) side of dBase.
float procSdLayerShell(float dBase, float thickness) {
    const float t = max(thickness, 0.0);
    return max(-dBase, dBase - t);
}

// Layer Boolean helpers (negative inside; return conservative signed bounds).
float procSdLayerUnion(float a, float b) { return min(a, b); }
float procSdLayerSmoothUnion(float a, float b, float k) {
    return procOpSmoothUnion(a, b, k);
}
float procSdLayerIntersection(float a, float b) { return max(a, b); }
float procSdLayerSubtract(float a, float b) { return max(a, -b); }
float procSdLayerSmoothSubtract(float a, float b, float k) {
    return procOpSmoothSubtraction(a, b, k);
}

// Generic volumetric material layer record: an SDF support, physical
// thickness (metres), coverage mask, appearance and material provenance id.
struct ProcSdfLayer {
    float sd;          // negative inside layer volume
    float thickness;   // world metres (shell/coating thickness where enabled)
    float coverage;    // [0,1] deterministic mask
    vec4 color;        // linear RGBA
    float roughness;
    float materialId;  // provenance id for transitions/debug views
};

ProcSdfLayer procSdfMakeLayer(float sd, float thickness, float coverage,
                              vec4 color, float roughness, float materialId) {
    ProcSdfLayer l;
    l.sd = sd;
    l.thickness = max(thickness, 0.0);
    l.coverage = clamp(coverage, 0.0, 1.0);
    l.color = color;
    l.roughness = clamp(roughness, 0.02, 1.0);
    l.materialId = materialId;
    return l;
}

// Smooth occurrence transition weight between two layer supports at a sample.
float procSdfLayerWeight(float sdA, float sdB, float transitionWidth) {
    return 1.0 - clamp(0.5 + 0.5 * (sdA - sdB) /
                                 max(transitionWidth, 1.0e-5),
                       0.0, 1.0);
}

// Smoothly blend two volumetric layers in a bounded transition band. The
// returned layer keeps the combined SDF (smooth union), appearance (colour/
// roughness) and the dominant provenance weight in `coverage`.
ProcSdfLayer procSdfBlendLayers(ProcSdfLayer a, ProcSdfLayer b,
                                float transitionWidth) {
    const float w = procSdfLayerWeight(a.sd, b.sd, transitionWidth);
    ProcSdfLayer r;
    r.sd = procOpSmoothUnion(a.sd, b.sd, transitionWidth);
    r.thickness = mix(a.thickness, b.thickness, w);
    r.coverage = mix(a.coverage, b.coverage, w);
    r.color = mix(a.color, b.color, w);
    r.roughness = mix(a.roughness, b.roughness, w);
    r.materialId = w > 0.5 ? a.materialId : b.materialId;
    return r;
}


#endif // PROCEDURAL_SDF_PROCEDURALSDFEXTENDEDPRIMITIVES_GLSL
