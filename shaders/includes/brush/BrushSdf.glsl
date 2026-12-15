#ifndef BRUSH_SDF_GLSL
#define BRUSH_SDF_GLSL

#include "../noise/Perlin.glsl"
#include "../sdf/SdfNoise.glsl"
#include "../sdf/effects/Effects.glsl"

// ── Brush SDF (set=1 binding=0) ────────────────────────────────────────────
// Shared by the brush preview raymarcher (BrushSdf.frag) and the solid
// shader's PAINT/REMOVE intersection test (SolidSurface.glsl). The field is a
// GLSL mirror of the CPU brush stack (sdf/primitives/*DistanceFunction + *DistanceEffect
// + SweepSignedDistanceFunction), with these documented approximations:
//   * Perlin effects use the engine's classic gradient noise (Perlin.glsl)
//     instead of stb_perlin; the fields are visually equivalent but not
//     bit-identical.
//   * The VoronoiCarve cell offsets use integer hash noise (sdfHashU) instead
//     of perlin-at-lattice; same cell structure, deterministic and cheap.
//   * Pyramid and tetrahedron are evaluated from the same world-space face
//     triangles and outward normals as the CPU (non-uniform scale included).
//   * The tetrahedron additionally bevels its edges by the sample-scale amount
//     in xBevel (CPU TetrahedronDistanceFunction parity), so the trilinear
//     octree field can resolve the silhouette without stair-stepping.
//   * SVG extrusion (sdfType 10) is CPU-only: the contour stream is not part
//     of this UBO, so the preview uses the tapered-capsule fallback.
// Layout must stay in sync with vulkan/ubo/BrushSdfUBO.hpp.
layout(std140, set = 1, binding = 0) uniform BrushSdfBlock {
    vec4  xTranslate;
    vec4  xScale;
    vec4  xRotation;     // quaternion xyzw
    vec4  xParams0;      // primitive params (prism: sides, radius, halfDepth)
    vec4  xParams1;      // capsule b.xyz / r2 in w
    vec4  xEffect0;      // amplitude, frequency, threshold, cellSize
    vec4  xEffect1;      // brightness, contrast, unused, unused
    vec4  xSweepStart;   // xyz = previous world translate
    vec4  xBounds;       // xyz = world bounding sphere center, w = radius
    uvec4 xFlags;        // x=sdfType, y=effectType+1 (0=off), z=material, w=sweep
    vec4  xHsv;          // xyz = paint tint HSV
    vec4  xViewport;     // xy = target size in pixels
    // Two-SDF interpolation (appended after xViewport; existing offsets stable).
    vec4  xInterp;       // x = factor, y = enabled
    vec4  xTargetTranslate;
    vec4  xTargetScale;
    vec4  xTargetRotation; // quaternion xyzw
    vec4  xTargetParams0;
    vec4  xTargetParams1;
    vec4  xTargetSweepStart;
    uvec4 xTargetFlags;  // x = sdfType, w = sweepMode
    vec4  xBevel;        // x = current tetra bevel, y = target tetra bevel
    // Recursive composite program control (appended, existing offsets stable):
    // x = enabled, y = instruction count, z = result stack slot, w = parameter count
    uvec4 xComposite;
} brush;

// Defined in CompositeBrushSdf.glsl, included at the end of this file.
float compositeBrushDistance(vec3 p);

// ── Transform helpers (CPU parity: inverse(quat) * (p - translate)) ─────────
vec3 brushRotate(vec3 v, vec4 q) {
    return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v);
}
vec3 brushRotateInv(vec3 v, vec4 q) {
    return brushRotate(v, vec4(-q.xyz, q.w));
}

// ── Primitives (exact mirrors of sdf/core/SDF.cpp) ───────────────────────────────
float brushSdBox(vec3 p, vec3 halfExtents) {
    vec3 q = abs(p) - halfExtents;
    return length(max(q, vec3(0.0))) + min(max(q.x, max(q.y, q.z)), 0.0);
}

float brushSdCapsule(vec3 p, vec3 a, vec3 b, float r) {
    vec3 pa = p - a, ba = b - a;
    float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-9), 0.0, 1.0);
    return length(pa - ba * h) - r;
}

float brushSdTaperedCapsule(vec3 p, vec3 a, vec3 b, float r1, float r2) {
    vec3 pa = p - a, ba = b - a;
    float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-9), 0.0, 1.0);
    float r = mix(r1, r2, h);
    return length(pa - ba * h) - r;
}

float brushSdTorus(vec3 p, vec2 t) {
    vec2 q = vec2(length(p.xz) - t.x, p.y);
    return length(q) - t.y;
}

float brushSdCylinder(vec3 p, float r, float h) {
    vec2 d = vec2(length(p.xz) - r, abs(p.y) - h);
    return min(max(d.x, d.y), 0.0) + length(max(d, vec2(0.0)));
}

float brushSdTaperedCylinder(vec3 p, float r1, float r2, float h) {
    vec2 q = vec2(length(p.xz), p.y);
    vec2 k1 = vec2(r2, h);
    vec2 k2 = vec2(r2 - r1, 2.0 * h);
    vec2 ca = vec2(q.x - min(q.x, (q.y < 0.0) ? r1 : r2), abs(q.y) - h);
    vec2 cb = q - k1 + k2 * clamp(dot(k1 - q, k2) / max(dot(k2, k2), 1e-9), 0.0, 1.0);
    float s = (cb.x < 0.0 && ca.y < 0.0) ? -1.0 : 1.0;
    return s * sqrt(min(dot(ca, ca), dot(cb, cb)));
}

float brushSdOctahedron(vec3 p, float s) {
    p = abs(p);
    float m = p.x + p.y + p.z - s;
    vec3 q;
    if (3.0 * p.x < m)      q = p.xyz;
    else if (3.0 * p.y < m) q = p.yzx;
    else if (3.0 * p.z < m) q = p.zxy;
    else                    return m * 0.57735027;
    float k = clamp(0.5 * (q.z - q.y + s), 0.0, s);
    return length(vec3(q.x, q.y - s + k, q.z - k));
}

// CPU SDF::cone: unit cone, apex at origin, base radius = height = 1.
float brushSdConeUnit(vec3 p) {
    const vec2 q = vec2(1.0, -1.0);
    vec2 w = vec2(length(p.xz), p.y);
    vec2 a = w - q * clamp(dot(w, q) / dot(q, q), 0.0, 1.0);
    vec2 b = w - q * vec2(clamp(w.x / q.x, 0.0, 1.0), 1.0);
    float k = sign(q.y);
    float d = min(dot(a, a), dot(b, b));
    float s = max(k * (w.x * q.y - w.y * q.x), k * (w.y - q.y));
    return sqrt(d) * sign(s);
}

float brushSdSegment(vec3 p, vec3 a, vec3 b) {
    vec3 pa = p - a, ba = b - a;
    float t = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-9), 0.0, 1.0);
    return length(pa - ba * t);
}

float brushSdTriangle(vec3 p, vec3 a, vec3 b, vec3 c) {
    vec3 ab = b - a, ac = c - a;
    vec3 n = cross(ab, ac);
    float nlen2 = dot(n, n);
    if (nlen2 < 1e-12) {
        return min(brushSdSegment(p, a, b), min(brushSdSegment(p, b, c), brushSdSegment(p, c, a)));
    }
    vec3 nn = n / sqrt(nlen2);
    float distPlane = dot(p - a, nn);
    vec3 proj = p - distPlane * nn;
    vec3 ap = proj - a, bp = proj - b, cp = proj - c;
    if (dot(cross(ab, ap), n) >= 0.0 &&
        dot(cross(c - b, bp), n) >= 0.0 &&
        dot(cross(a - c, cp), n) >= 0.0) {
        return abs(distPlane);
    }
    return min(brushSdSegment(p, a, b), min(brushSdSegment(p, b, c), brushSdSegment(p, c, a)));
}

// World-space face inside test (outward normal from the face winding, flipped
// toward the convex centroid). Matches the CPU cached normal test.
bool brushFaceInside(vec3 p, vec3 a, vec3 b, vec3 c, vec3 geoCenter) {
    vec3 n = normalize(cross(b - a, c - a));
    if (dot(n, geoCenter - a) > 0.0) n = -n;
    return dot(p - a, n) <= 0.0;
}

// Primitive-local unit vertex -> world, using the brush model transform. The
// same transform order as the CPU: translate + rotation * (local * scale).
vec3 brushModelVertex(vec3 local, vec3 xlate, vec3 s, vec4 rot) {
    return xlate + brushRotate(local * s, rot);
}

// Exact world-space pyramid SDF (CPU PyramidDistanceFunction). The old shader
// evaluated the unit pyramid in local space and multiplied by min(scale),
// which only matches the CPU for uniform scale.
float brushSdPyramidWorld(vec3 p, vec3 xlate, vec3 s, vec4 rot) {
    const float a = 0.70710678;
    vec3 apex = brushModelVertex(vec3(0.0, 1.0, 0.0), xlate, s, rot);
    vec3 v0 = brushModelVertex(vec3(-a, 0.0, -a), xlate, s, rot);
    vec3 v1 = brushModelVertex(vec3( a, 0.0, -a), xlate, s, rot);
    vec3 v2 = brushModelVertex(vec3( a, 0.0,  a), xlate, s, rot);
    vec3 v3 = brushModelVertex(vec3(-a, 0.0,  a), xlate, s, rot);
    vec3 geoCenter = (apex + v0 + v1 + v2 + v3) * 0.2;

    float d0 = brushSdTriangle(p, apex, v0, v1);
    float d1 = brushSdTriangle(p, apex, v1, v2);
    float d2 = brushSdTriangle(p, apex, v2, v3);
    float d3 = brushSdTriangle(p, apex, v3, v0);
    float db0 = brushSdTriangle(p, v0, v1, v2);
    float db1 = brushSdTriangle(p, v2, v3, v0);
    float dist = min(min(min(d0, d1), min(d2, d3)), min(db0, db1));

    bool inside =
        brushFaceInside(p, apex, v0, v1, geoCenter) &&
        brushFaceInside(p, apex, v1, v2, geoCenter) &&
        brushFaceInside(p, apex, v2, v3, geoCenter) &&
        brushFaceInside(p, apex, v3, v0, geoCenter) &&
        brushFaceInside(p, v0, v1, v2, geoCenter) &&
        brushFaceInside(p, v2, v3, v0, geoCenter);
    return inside ? -dist : dist;
}

// Exact face-plane tetrahedron with an optional sampling-scale edge bevel.
// The four face planes are always exact. A positive `bevel` moves each plane
// inward by that amount and offsets the resulting tetrahedron's distance by
// +bevel: faces stay on their original planes and the six edges (and four
// vertices) get a C1 bevel of radius `bevel`. This is the GPU twin of the CPU
// TetrahedronDistanceFunction; the bevel lets the octree's trilinear cell
// field resolve the silhouette instead of scalloping a sharp edge.
float brushSdTetrahedronWorld(vec3 p, vec3 xlate, vec3 s, vec4 rot, float bevel) {
    // Conventional base-anchored regular tetrahedron: equilateral base on
    // y=0, apex at y=1, base circumradius 1/sqrt(2).
    const float r = 0.70710678;
    const float r3 = 0.61237244; // sqrt(3)/2 * base circumradius
    vec3 v0 = brushModelVertex(vec3(0.0, 1.0, 0.0), xlate, s, rot);
    vec3 v1 = brushModelVertex(vec3(0.0, 0.0, r), xlate, s, rot);
    vec3 v2 = brushModelVertex(vec3(-r3, 0.0, -0.5 * r), xlate, s, rot);
    vec3 v3 = brushModelVertex(vec3( r3, 0.0, -0.5 * r), xlate, s, rot);
    vec3 geoCenter = (v0 + v1 + v2 + v3) * 0.25;

    vec3 n0 = normalize(cross(v1 - v0, v2 - v0));
    vec3 n1 = normalize(cross(v2 - v0, v3 - v0));
    vec3 n2 = normalize(cross(v3 - v0, v1 - v0));
    vec3 n3 = normalize(cross(v2 - v1, v3 - v1));
    if (dot(n0, geoCenter - v0) > 0.0) n0 = -n0;
    if (dot(n1, geoCenter - v0) > 0.0) n1 = -n1;
    if (dot(n2, geoCenter - v0) > 0.0) n2 = -n2;
    if (dot(n3, geoCenter - v1) > 0.0) n3 = -n3;
    float c0 = dot(n0, v0), c1 = dot(n1, v0), c2 = dot(n2, v0), c3 = dot(n3, v1);
    // Keep the inset tetrahedron well-conditioned for flat/non-uniform
    // transforms, matching the CPU inradius clamp.
    float inradius = min(min(-dot(geoCenter - v0, n0), -dot(geoCenter - v0, n1)),
                         min(-dot(geoCenter - v0, n2), -dot(geoCenter - v1, n3)));
    bevel = min(bevel, 0.5 * max(inradius, 0.0));

    if (bevel > 0.0) {
        // Inset vertex v is the intersection of the three inset face planes
        // incident to v. The normals are rows of the system, so transpose the
        // GLM/GLSL column-major mat3.
        mat3 A0 = transpose(mat3(n0, n1, n2));
        mat3 A1 = transpose(mat3(n0, n2, n3));
        mat3 A2 = transpose(mat3(n0, n1, n3));
        mat3 A3 = transpose(mat3(n1, n2, n3));
        float det = min(min(abs(determinant(A0)), abs(determinant(A1))),
                        min(abs(determinant(A2)), abs(determinant(A3))));
        if (det > 1e-8) {
            v0 = inverse(A0) * vec3(c0 - bevel, c1 - bevel, c2 - bevel);
            v1 = inverse(A1) * vec3(c0 - bevel, c2 - bevel, c3 - bevel);
            v2 = inverse(A2) * vec3(c0 - bevel, c1 - bevel, c3 - bevel);
            v3 = inverse(A3) * vec3(c1 - bevel, c2 - bevel, c3 - bevel);
        } else {
            bevel = 0.0;
        }
    }

    float d0 = brushSdTriangle(p, v0, v1, v2);
    float d1 = brushSdTriangle(p, v0, v2, v3);
    float d2 = brushSdTriangle(p, v0, v3, v1);
    float d3 = brushSdTriangle(p, v1, v2, v3);
    float dist = min(min(d0, d1), min(d2, d3));

    bool inside =
        dot(p - v0, n0) <= 0.0 &&
        dot(p - v0, n1) <= 0.0 &&
        dot(p - v0, n2) <= 0.0 &&
        dot(p - v1, n3) <= 0.0;
    return (inside ? -dist : dist) - bevel;
}

// Regular N-gon in XY with circumradius `radius`, first vertex on +X. O(1)
// symmetry fold: rotate by -pi/N so the edge normal sits on +X, fold the angle
// into [-pi/N, pi/N] and measure the folded point against the edge half-planes
// (apothem a = R cos(pi/N), edge half-length e = R sin(pi/N)).
float brushSdRegularPolygon(vec2 p, float sides, float radius) {
    float n = max(sides, 3.0);
    radius = max(radius, 1e-4);
    float an = 3.14159265358979323846 / n;
    float c0 = cos(an), s0 = sin(an);
    vec2 p1 = vec2(c0 * p.x + s0 * p.y, -s0 * p.x + c0 * p.y); // rotate by -an (edge normal -> +X)
    if (dot(p1, p1) < 1e-12) return -radius * cos(an); // atan(0, 0) is undefined; centre is -apothem
    float theta = atan(p1.y, p1.x);
    float period = 2.0 * an;
    float phi = mod(theta + an, period) - an;
    float delta = phi - theta;
    float cd = cos(delta), sd = sin(delta);
    vec2 q = vec2(cd * p1.x - sd * p1.y, sd * p1.x + cd * p1.y);
    float a = radius * cos(an);
    float e = radius * sin(an);
    if (q.x <= a && abs(q.y) <= e) return q.x - a;
    return length(vec2(max(q.x - a, 0.0), max(abs(q.y) - e, 0.0)));
}

// Generic N-sided regular prism: the XY polygon extruded along local Z from
// -halfDepth to +halfDepth. Exact extrusion of the 2D distance.
float brushSdPrism(vec3 p, float sides, float radius, float halfDepth) {
    float d2 = brushSdRegularPolygon(p.xy, max(sides, 3.0), max(radius, 1e-4));
    float dz = abs(p.z) - max(halfDepth, 1e-4);
    vec2 w = vec2(max(d2, 0.0), max(dz, 0.0));
    return length(w) + min(max(d2, dz), 0.0);
}

// ── Primitive dispatch (sdfType → local-space field) ────────────────────────
// `xlate` is the primitive's own world translate so the sweep path can
// evaluate the START placement with the same routine.
float brushPrimitiveAt(vec3 p, vec3 xlate, vec3 scale, vec4 rot,
                       uint type, vec4 params0, vec4 params1, float bevel) {
    vec3 pos = brushRotateInv(p - xlate, rot);
    vec3 s = max(abs(scale), vec3(1e-6));
    float minS = min(min(s.x, s.y), s.z);
    if (type == 0u) {          // Sphere (scale = radii)
        vec3 q = abs(pos) / s;
        return (length(q) - 1.0) * minS;
    } else if (type == 1u) {   // Box (scale = half extents)
        return brushSdBox(pos, s);
    } else if (type == 2u) {   // Capsule
        return brushSdCapsule(pos / s, params0.xyz, params1.xyz, params0.w) * minS;
    } else if (type == 3u) {   // Octahedron
        return brushSdOctahedron(pos / s, 1.0) * minS;
    } else if (type == 4u) {   // Pyramid (exact world-space convex SDF)
        return brushSdPyramidWorld(p, xlate, s, rot);
    } else if (type == 5u) {   // Torus
        return brushSdTorus(pos / s, params0.xy) * minS;
    } else if (type == 6u) {   // Cone
        return brushSdConeUnit(pos / s - vec3(0.0, 1.0, 0.0)) * minS;
    } else if (type == 7u) {   // Cylinder
        return brushSdCylinder(pos / s, 0.5, 1.0) * minS;
    } else if (type == 8u) {   // Tapered cylinder
        return brushSdTaperedCylinder(pos / s, params0.x, params0.y, 0.5) * minS;
    } else if (type == 11u) {  // Tetrahedron (exact face planes, sampled-scale edge bevel)
        return brushSdTetrahedronWorld(p, xlate, s, rot, bevel);
    } else if (type == 12u) {  // Prism (params0 = sides, radius, halfDepth)
        return brushSdPrism(pos / s, params0.x, params0.y, params0.z) * minS;
    }                          // 9 = Tapered capsule, 10 = SVG (unsupported preview)
    return brushSdTaperedCapsule(pos / s, params0.xyz, params1.xyz, params0.w, params1.w) * minS;
}

// Sweep trail (CPU SweepSignedDistanceFunction): the start/end transforms
// share scale and rotation, so the inverse-mix collapses to evaluating the
// START placement at the point offset from the start center.
// The three placements (no sweep / degenerate sweep / swept) resolve the
// sample point first and share ONE brushPrimitiveAt() call site. The primitive
// dispatch is the largest block in this file, and every extra call site is
// cloned again by the driver's inliner in every shader that shades with the
// brush (SolidSurface.glsl's PAINT/REMOVE test, the brush preview, the octree
// raymarch's shading body). One call site keeps the compiled fragment small.
float brushRawDistanceShape(vec3 p, vec3 translate, vec3 sweepStart,
                           vec3 scale, vec4 rot, uint type,
                           vec4 params0, vec4 params1, bool sweep, float bevel)
{
    vec3 sampleP = p;
    vec3 sampleXlate = translate;
    if (sweep) {
        vec3 posA = sweepStart;
        vec3 posB = translate;
        vec3 seg = posB - posA;
        float segLenSq = dot(seg, seg);
        if (segLenSq >= 1e-8) {
            float t = clamp(dot(p - posA, seg) / segLenSq, 0.0, 1.0);
            vec3 closest = posA + t * seg;
            sampleP = posA + brushRotate(brushRotateInv(p - closest, rot), rot);
            sampleXlate = posA;
        }
    }
    return brushPrimitiveAt(sampleP, sampleXlate, scale, rot, type, params0, params1, bevel);
}

float brushRawDistance(vec3 p) {
    return brushRawDistanceShape(p, brush.xTranslate.xyz, brush.xSweepStart.xyz,
                                 brush.xScale.xyz, brush.xRotation, brush.xFlags.x,
                                 brush.xParams0, brush.xParams1,
                                 brush.xFlags.w != 0u, brush.xBevel.x);
}

// Target operand for two-SDF interpolation. Its effect parameters are unused:
// the source entry's effect is applied to the mixed field in brushDistance().
float brushTargetRawDistance(vec3 p) {
    return brushRawDistanceShape(p, brush.xTargetTranslate.xyz,
                                 brush.xTargetSweepStart.xyz,
                                 brush.xTargetScale.xyz, brush.xTargetRotation,
                                 brush.xTargetFlags.x, brush.xTargetParams0,
                                 brush.xTargetParams1, brush.xTargetFlags.w != 0u,
                                 brush.xBevel.y);
}

// Raw field used by the effect path: source field, or the blended source/target
// when interpolation is enabled. The interpolation factor is clamped so the
// mixed field stays 1-Lipschitz.
float brushRawDistanceMixed(vec3 p) {
    float d = brushRawDistance(p);
    if (brush.xInterp.y < 0.5) return d;
    float t = clamp(brush.xInterp.x, 0.0, 1.0);
    return mix(d, brushTargetRawDistance(p), t);
}

// ── Effect warp shared by the single brush and composite primitives ────────
// Selects only the sample point and an affine correction (bias, divisor) for
// the raw field. Keeping this in one function avoids cloning the effect maths
// in every shader that evaluates a composite brush.
void brushEffectWarp(vec3 p, vec3 localP, vec4 effect0, vec4 effect1, uint effect,
                     out vec3 sampleP, out float bias, out float divisor) {
    vec3 translate = p - localP;
    float amp = effect0.x;
    float freq = max(effect0.y, 1e-6);
    float brightness = effect1.x;
    float contrast = effect1.y;

    sampleP = p;
    bias = 0.0;    // added to the raw field before scaling
    divisor = 1.0; // Lipschitz bound of the warped field

    if (effect == 1u) {  // PerlinDistort
        vec3 n = sdfEffectPerlinDistort(localP, freq, brightness, contrast);
        sampleP = localP + amp * n + translate;
        divisor = 1.0 + 18.0 * amp * freq;
    } else if (effect == 2u) {  // PerlinCarve
        float noise = sdfEffectBc(sdfEffectCarveFractal(localP, effect0.z, freq), brightness, contrast);
        bias = noise * amp;
        divisor = 1.0 + amp * freq * 6.0;
    } else if (effect == 3u) {  // SineDistort
        vec3 np = localP + (amp * 0.5) * sdfEffectSineDisplacement(localP, freq);
        sampleP = np + translate;
        divisor = 1.0 + 1.5 * amp * freq;
    } else if (effect == 4u && effect0.w > 1e-6) {
        // VoronoiCarve: conservative world-space SDF (matches the CPU
        // VoronoiCarveDistanceEffect). The 1/sqrt(3) Voronoi value gradient and
        // the 0.3 Perlin domain warp (bounded by 2x) both scale the carve; the
        // contrast also scales the noise, so it must be part of the Lipschitz
        // bound. Brightness is only an offset.
        float cell = effect0.w;
        float noise = sdfEffectBc(sdfEffectVoronoi3D(localP, cell), brightness, contrast);
        float maxGrad = abs(amp * contrast) * 2.0 / (sqrt(3.0) * cell);
        bias = -amp * noise;
        divisor = 1.0 + maxGrad;
    } else if (effect == 5u) {  // RidgedNoiseDistort
        // Conservative bound: the normalized ridge field has an analytic
        // gradient bound of 18.3 per unit frequency; remapping it to [-1, 1]
        // doubles that to 36.6.
        vec3 n = sdfEffectRidgedDistort(localP, freq, brightness, contrast);
        sampleP = localP + amp * n + translate;
        divisor = 1.0 + 36.6 * abs(amp) * freq *
                        max(1.0, abs(contrast));
    } else if (effect == 6u) {  // RidgedNoiseCarve
        float noise = sdfEffectBc(
            sdfEffectRidgedCarveFractal(localP, effect0.z, freq),
            brightness, contrast);
        bias = noise * amp;
        divisor = 1.0 + 18.3 * abs(amp) * freq *
                        max(1.0, abs(contrast));
    }
    // effect == 0 (off) and a zero-cell VoronoiCarve fall through with no
    // distortion: sampleP = p, bias = 0, divisor = 1 (the old early returns).
}

// ── Public field evaluation ─────────────────────────────────────────────────
// World-space signed distance of the brush volume. Effects wrap the primitive
// (or its sweep) exactly like applyBrushWithEffect does on the CPU. A
// composite program, when enabled, is evaluated from its flattened instruction
// buffer instead of the single-primitive UBO path.
float brushDistance(vec3 p) {
    if (brush.xComposite.x != 0u) return compositeBrushDistance(p);

    vec3 sampleP;
    float bias;
    float divisor;
    brushEffectWarp(p, p - brush.xTranslate.xyz, brush.xEffect0, brush.xEffect1,
                    brush.xFlags.y, sampleP, bias, divisor);
    return (brushRawDistanceMixed(sampleP) + bias) / divisor;
}

#include "CompositeBrushSdf.glsl"

// Bounding-sphere early-out shared by the preview, the solid PAINT/REMOVE
// test and the gradient taps.
bool brushInsideBounds(vec3 p) {
    float r = brush.xBounds.w;
    if (r <= 0.0) return false;
    vec3 d = p - brush.xBounds.xyz;
    return dot(d, d) <= r * r;
}

#endif  // BRUSH_SDF_GLSL
