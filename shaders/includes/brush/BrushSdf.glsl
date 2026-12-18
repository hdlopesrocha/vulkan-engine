#ifndef BRUSH_SDF_GLSL
#define BRUSH_SDF_GLSL

#include "../noise/Perlin.glsl"
#include "../sdf/SdfNoise.glsl"
#include "../sdf/effects/Effects.glsl"

#include "BrushSdfPrimitives.glsl"

// ── Brush SDF (set=1 binding=0) ────────────────────────────────────────────
// Shared by the brush preview raymarcher (BrushSdf.frag) and the solid
// shader's PAINT/REMOVE intersection test (SolidSurface.glsl). The field is a
// GLSL mirror of the CPU brush stack (src/geometry/sdf/primitives/*DistanceFunction + *DistanceEffect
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
// Layout must stay in sync with src/render/gpu/ubo/BrushSdfUBO.hpp.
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

// Sweep trail (CPU SweepSignedDistanceFunction): the start/end transforms
// share scale and rotation, so the inverse-mix collapses to evaluating the
// START placement at the point offset from the start center.
// The three placements (no sweep / degenerate sweep / swept) resolve the
// sample point first and share ONE brushPrimitiveAt() call site. The primitive
// dispatch is the largest block in the shared primitive library, and every
// extra call site is cloned again by the driver's inliner in every shader that shades with the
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
