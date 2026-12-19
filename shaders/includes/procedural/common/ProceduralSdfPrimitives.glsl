#ifndef PROCEDURAL_SDF_PROCEDURALSDFPRIMITIVES_GLSL
#define PROCEDURAL_SDF_PROCEDURALSDFPRIMITIVES_GLSL

// Core SDF primitives, CSG operators and analytic cavity/AO helpers.
#include "ProceduralSdfNoise.glsl"
// ── SDF primitives ─────────────────────────────────────────────────────

float procSdRoundBox(vec3 p, vec3 b, float r) {
    const vec3 q = abs(p) - b;
    return length(max(q, vec3(0.0))) + min(max(q.x, max(q.y, q.z)), 0.0) - r;
}

float procSdSphere(vec3 p, float r) { return length(p) - r; }

// Conservative 1-Lipschitz ellipsoid field. The zero set (k0 = 1) and the
// sign are identical to the classic IQ approximation k0*(k0-1)/k1, but that
// approximation is discontinuous at the centre (k0/k1 has a direction limit)
// and is not 1-Lipschitz for eccentric radii. Scaling (k0 - 1) by the smallest
// radius gives ||grad|| = r_min * ||(p/r^2)/k0|| <= 1 everywhere, including the
// centre where the field equals -r_min.
float procSdEllipsoid(vec3 p, vec3 r) {
    const vec3 rr = max(r, vec3(1.0e-5));
    const float rmin = min(rr.x, min(rr.y, rr.z));
    return (length(p / rr) - 1.0) * rmin;
}

float procSdCapsule(vec3 p, vec3 a, vec3 b, float r) {
    const vec3 pa = p - a;
    const vec3 ba = b - a;
    const float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1.0e-6), 0.0, 1.0);
    return length(pa - ba * h) - r;
}

float procSdVerticalCapsule(vec3 p, float h, float r) {
    vec3 q = p;
    q.y -= clamp(q.y, -h, h);
    return length(q) - r;
}

float procSdCylinder(vec3 p, float h, float r) {
    const vec2 d = abs(vec2(length(p.xz), p.y)) - vec2(r, h);
    return min(max(d.x, d.y), 0.0) + length(max(d, vec2(0.0)));
}

float procSdTorus(vec3 p, vec2 t) {
    const vec2 q = vec2(length(p.xz) - t.x, p.y);
    return length(q) - t.y;
}

// Regular hexagon in XY, extruded along Z (h.x = circumradius, h.y = half
// height).
float procSdHexPrism(vec3 p, vec2 h) {
    const vec3 k = vec3(-0.8660254, 0.5, 0.57735);
    p = abs(p);
    p.xy -= 2.0 * min(dot(k.xy, p.xy), 0.0) * k.xy;
    const vec2 d = vec2(
        length(p.xy - vec2(clamp(p.x, -k.z * h.x, k.z * h.x), h.x)) *
            sign(p.y - h.x),
        p.z - h.y);
    return min(max(d.x, d.y), 0.0) + length(max(d, vec2(0.0)));
}

// 2D signed distance to a regular hexagon (positive inside), circumradius r.
float procSdHexagon2(vec2 p, float r) {
    const vec3 k = vec3(-0.8660254, 0.5, 0.57735);
    p = abs(p);
    p -= 2.0 * min(dot(k.xy, p), 0.0) * k.xy;
    p -= vec2(clamp(p.x, -k.z * r, k.z * r), r);
    return -length(p) * sign(p.y);
}

// ── SDF operators ──────────────────────────────────────────────────────

float procOpUnion(float a, float b) { return min(a, b); }

float procOpSmoothUnion(float a, float b, float k) {
    const float h = clamp(0.5 + 0.5 * (b - a) / max(k, 1.0e-5), 0.0, 1.0);
    return mix(b, a, h) - k * h * (1.0 - h);
}

float procOpSmoothSubtraction(float a, float b, float k) {
    const float h = clamp(0.5 - 0.5 * (b + a) / max(k, 1.0e-5), 0.0, 1.0);
    return mix(a, -b, h) + k * h * (1.0 - h);
}

float procOpSmoothIntersection(float a, float b, float k) {
    const float h = clamp(0.5 - 0.5 * (b - a) / max(k, 1.0e-5), 0.0, 1.0);
    return mix(b, a, h) + k * h * (1.0 - h);
}

// ── Analytic top surface of SDF primitives ─────────────────────────────
// The generator stores a height field, so each primitive contributes the z of
// its top surface at (x, y). These helpers are the exact top caps of the SDF
// shapes above; using them (instead of a generic 2D mask) is what gives bricks
// real bevels, pebbles real domes and roof tiles real curvature.

// Rounded box centred at the origin: half extents `b`, corner radius `r`.
float procRoundBoxTop(vec2 xy, vec3 b, float r) {
    const vec2 q = max(abs(xy) - b.xy, vec2(0.0));
    const float d2 = r * r - dot(q, q);
    return b.z + (d2 > 0.0 ? sqrt(d2) : 0.0);
}

float procSphereTop(vec2 xy, float r) {
    const float d2 = r * r - dot(xy, xy);
    return d2 > 0.0 ? sqrt(d2) : 0.0;
}

float procEllipsoidTop(vec2 xy, vec3 r) {
    const vec2 q = xy / max(r.xy, vec2(1.0e-5));
    const float d2 = 1.0 - dot(q, q);
    return r.z * (d2 > 0.0 ? sqrt(d2) : 0.0);
}

// Dome rising from a circular footprint of `radius` to `height`.
float procDomeTop(vec2 xy, float radius, float height) {
    const float d2 = 1.0 - dot(xy, xy) / max(radius * radius, 1.0e-6);
    return height * (d2 > 0.0 ? sqrt(d2) : 0.0);
}

// Half-cylinder along Y: `x` is the offset from the crown, `r` the radius.
float procBarrelTop(float x, float r) {
    const float d2 = r * r - x * x;
    return d2 > 0.0 ? sqrt(d2) : 0.0;
}

// Flat hexagon top with a rounded/beveled rim.
float procHexTop(vec2 xy, float radius, float height, float bevel) {
    const float edge = procSdHexagon2(xy, radius);
    return height * smoothstep(0.0, max(bevel, 1.0e-4), edge);
}

// ── Cavity / AO helpers ────────────────────────────────────────────────

// Darken a joint/gap: `edge` is the distance to the joint centre line,
// `width` the joint half-width, `depth` the occlusion strength.
float procJointAO(float edge, float width, float depth) {
    return 1.0 - clamp(depth, 0.0, 1.0) *
                     (1.0 - smoothstep(0.0, max(width, 1.0e-4), edge));
}

// Soft occlusion for a gap between packed shapes.
float procGapAO(float edge, float width, float depth) {
    return 1.0 - clamp(depth, 0.0, 1.0) *
                     (1.0 - smoothstep(0.0, max(width, 1.0e-4), edge));
}

// Approximate SDF occlusion: a point close to surrounding material is darker.
// `distance` is the SDF value of the *other* geometry (positive outside).
float procSdfOcclusion(float distance, float radius, float strength) {
    return 1.0 - clamp(strength, 0.0, 1.0) *
                     (1.0 - smoothstep(0.0, max(radius, 1.0e-4), distance));
}


#endif // PROCEDURAL_SDF_PROCEDURALSDFPRIMITIVES_GLSL
