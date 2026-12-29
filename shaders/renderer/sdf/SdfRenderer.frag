#version 450

#include "../../types/SdfContainer.glsl"
#include "../../types/SdfDefinition.glsl"
#include "../../types/SdfDeformFlags.glsl"
#include "../../types/SdfGlyphRecord.glsl"
#include "../../types/SdfGridCell.glsl"
#include "../../types/SdfInstance.glsl"
#include "../../types/SdfMaterial.glsl"
#include "../../ubo/SdfParamsUBO.glsl"
#include "../../types/SmokeSample.glsl"

// Generic SDF raymarcher: surface + volume + emissive + transparent modes
// sharing one traversal. Container proxy -> ray/AABB -> scene-depth clamp ->
// uniform-grid DDA (empty-space skipping) -> candidate AABB test ->
// combined SDF (adaptive stepping) -> density/temperature/emission
// front-to-back accumulation with early termination.

// C1/L14 (perf report 25): pipeline-variant specialization via compile-time
// defines. The Makefile builds one .spv per variant from THIS single source
// (there is no SdfRendererVolume.* twin anymore):
//   SDF_VARIANT 0 = generic (default): full traversal, pixel-identical to the
//     legacy module; bound for volume/emissive modes (and as the fallback for
//     every mode while a variant module is missing).
//   SDF_VARIANT 1 = surface: the smoke two-phase resolve is compiled out (it
//     only runs for renderMode 1/2, so surface/transparent modes never enter
//     it); bound when renderMode_ is Surface/Transparent. The runtime
//     sdfParams.renderMode read below stays as a correctness backstop, so
//     binding the "wrong" variant still renders correctly (only slower).
//   SDF_STRIP_DEBUG 0 = keep the smoke/fire debug ramps (default, shipping
//     behavior). 1 compiles the ~70 lines of debug-view code out; wiring a
//     stripped non-debug pipeline + selection is TODO (needs an app run).
#ifndef SDF_VARIANT
#define SDF_VARIANT 0
#endif
#ifndef SDF_STRIP_DEBUG
#define SDF_STRIP_DEBUG 0
#endif

#include "../../includes/Locations.glsl"

layout(location = VARY_POSWORLD) in vec3 fragWorldPos;
layout(location = VARY_BRUSHPATCH) flat in int fragContainerIndex;

#include "../../includes/SceneBindings.glsl"
// Scene texture arrays (set 0 bindings 1/2/3/12/13); the main scene set is
// already first in the pipeline layout.
#include "../../includes/Textures.glsl"
#include "../../includes/sdf/SdfMaterial.glsl"
#include "../../includes/sdf/SdfPrimitives.glsl"
#include "../../includes/sdf/SdfOps.glsl"
#include "../../includes/sdf/SdfModel.glsl"
#include "../../includes/sdf/SdfNoise.glsl"
// SDF grass retired (bladed grass in VegetationRenderer).
#include "../../includes/sdf/SdfSmoke.glsl"
// Shared wind field (set 0, binding 27) for the flame lean below. Requires
// perlin.glsl (perlinNoise3D) before wind_field.glsl. Set 0 is the global
// scene set, already first in this pipeline's layout (SdfRenderer), whose
// binding 27 carries VERTEX|FRAGMENT|COMPUTE stage flags — no C++ change.
#include "../../includes/noise/Perlin.glsl"
#include "../../includes/weather/WindField.glsl"
#include "../../includes/weather/Clouds.glsl"
#include "../../includes/weather/AtmosphereLut.glsl"
#include "../../includes/sdf/SdfVegetation.glsl"
#include "../../includes/sdf/SdfPitchGrass.glsl"

layout(std430, set = 1, binding = 0) readonly buffer SdfInstanceBuffer {
    SdfInstance sdfInstances[];
};
layout(std430, set = 1, binding = 1) readonly buffer SdfDefinitionBuffer {
    SdfDefinition sdfDefinitions[];
};
layout(std430, set = 1, binding = 2) readonly buffer SdfMaterialBuffer {
    SdfMaterial sdfMaterials[];
};
layout(std430, set = 1, binding = 3) readonly buffer SdfContainerBuffer {
    SdfContainer sdfContainers[];
};
layout(std430, set = 1, binding = 4) readonly buffer SdfGridCellBuffer {
    SdfGridCell sdfGridCells[];
};
layout(std430, set = 1, binding = 5) readonly buffer SdfGridIndexBuffer {
    uint sdfGridIndices[];
};
layout(std140, set = 1, binding = 6) uniform SdfParamsBlock {
    SdfParamsUBO sdfParams;
};
layout(set = 1, binding = 7) uniform sampler2D sdfSceneDepth;
layout(set = 1, binding = 9) uniform sampler2D sdfWaterDepth;
// Text glyphs: one atlas for the whole text object (set=1 binding=12) and one
// record per unique glyph (binding=11). TextGlyph instances carry the record
// index in SdfInstance::glyphIdx.
layout(set = 1, binding = 12) uniform sampler2D sdfGlyphAtlas;
layout(std430, set = 1, binding = 11) readonly buffer SdfGlyphBuffer {
    SdfGlyphRecord sdfGlyphs[];
};
// Needs the atlas sampler + record, so it is not part of sdfPrimitive()'s
// (p, p0, p1) dispatcher; sdfEvalInstance() calls it for SDF_PRIM_TEXT_GLYPH.
#include "../../includes/sdf/primitives/TextGlyph.glsl"
// SDF march counters (SdfProfileCounters, set=1 binding 10): fragment-atomic
// target written ONLY while the profiler gate is non-zero, so the default
// path pays a uniform branch and no atomics. Layout shared with
// src/geometry/sdf/types/SdfProfileCounters.hpp:
//   0 rays, 1 steps, 2 cellVisits, 3 candidates, 4 hits, 5 enabled.
layout(std430, set = 1, binding = 10) buffer SdfProfileBuffer {
    uint sdfCounters[];
};
// L14 (report 27): the profiler gate word (sdfCounters[5] above) is uniform
// per draw, so it arrives as a push constant instead of an indexed SSBO load
// per invocation: identical branch behavior, one less SSBO load per covered
// pixel. render() pushes the same 0/1 it writes into sdfCounters[5]; the
// counters buffer stays bound (atomics still target it while enabled).
layout(push_constant) uniform SdfProfilerPC {
    uint profilerEnabled;
} sdfProfiler;

layout(location = FRAG_OUT_COLOR) out vec4 outColor;

// ── Step-budget proof + march magic constants (perf report 25 L15, M12) ────
// One block deriving every march-path constant and its interaction, so the
// next tuning pass does not re-break sphere-tracing conservatism:
//   SDF_MAX_STEPS_HARD = 256: compiler-visible absolute loop bound only.
//     The EFFECTIVE budget is sdfParams.maxSteps (M12 tier: 64 Maximum
//     reference, 32 Minimal), clamped at :407-409. No ray can out-step the
//     tier budget; the hard cap only bounds the unrolled trip count.
//   SDF_MAX_CANDIDATES = 8: grid cells store at most 8 instance indices, so
//     a step evaluates at most the FIRST 8 in grid order (:565,573-609).
//     Known skew (report C3): first-N is not nearest-N; turbulence-widened
//     skipR below admits MORE candidates, never fewer. Cap evaluated
//     candidates per step (nearest-N by AABB distance) before touching this.
//   Lipschitz 0.5 halving (:231-233): noise/spike deformations are not
//     metric (|grad d| can exceed 1 by ~deform amplitude / feature size), so
//     deformed definitions halve the canonical distance and the world step
//     (d * ds) can no longer overestimate. Undeformed paths skip it:
//     exact distances there. A uniform factor
//     cancels in the normal normalize, so shading is unaffected — only the
//     step bound turns conservative (up to 2x more steps through deformed
//     fields: the M12 Minimal tier pays this back with fewer budgeted steps).
//   DDA epsilon 1e-4 (:560,620): guaranteed minimum progress per iteration.
//     A ray exactly on a cell boundary face has dtCell == 0 there and would
//     otherwise advance only minStep per iteration and stall inside the step
//     budget (the half-screen "no smoke" cross when the camera sat on a grid
//     wall). Every advance adds the epsilon on top of max(jump, minStep).
//   Dither 1/8 wavelength (:395-403): breaks the coherent per-pixel step
//     phase that drew dashed rings along cloud silhouettes. Scaled by the
//     noise wavelength (1/noiseScale) so small/flame scenes stay unaffected;
//     bounded (< wl/8) so it never skips a thin feature.
//   skipR widening (:586): skipR = maxStep + 0.1 + abs(turbulence). The
//     maxStep + 0.1 term keeps the AABB pre-test from rejecting instances
//     whose surface is within one step; the turbulence term widens
//     acceptance exactly where the field deforms (conservative: fewer
//     skips, never missed hits). Interaction: halving x widening x the
//     fixed 12-sample resolve is the worst-case pixel (64 x 8 x noise +
//     12); the M12 tiers scale all three levers together (steps, pixel
//     block, smoke samples) so the product falls faster than any lever
//     alone. Step-budget proof: max overstep = maxStep * safety < min
//     feature size at each LOD tier; keep it so when retuning.
const int SDF_MAX_STEPS_HARD = 256;
const uint SDF_MAX_CANDIDATES = 8u;

bool sdfRayAabb(vec3 ro, vec3 rd, vec3 bMin, vec3 bMax,
                out float tEnter, out float tExit) {
    vec3 invDir = vec3(
        (abs(rd.x) > 1e-12) ? (1.0 / rd.x) : 1e12,
        (abs(rd.y) > 1e-12) ? (1.0 / rd.y) : 1e12,
        (abs(rd.z) > 1e-12) ? (1.0 / rd.z) : 1e12);
    vec3 t0 = (bMin - ro) * invDir;
    vec3 t1 = (bMax - ro) * invDir;
    vec3 tSmaller = min(t0, t1);
    vec3 tBigger = max(t0, t1);
    tEnter = max(max(tSmaller.x, tSmaller.y), tSmaller.z);
    tExit = min(min(tBigger.x, tBigger.y), tBigger.z);
    return tExit > max(tEnter, 0.0);
}

// H5: one depth-texture tap -> ray distance WITHOUT a second invVP
// reconstruct (1e5 when the texel is empty/far). clipA = VP*vec4(ro,1) and
// clipB = VP*vec4(rd,0) are built ONCE per pixel at the call site; each tap
// then solves the ray depth t from raw = (Az+Bz*t)/(Aw+Bw*t):
//   t = (Az - raw*Aw) / (raw*Bw - Bz).
// The tap sits on the same UV as the ray build, so the reconstructed point
// lies on this ray (up to float rounding) and t == distance(ro, w) with the
// normalized rd. Shared by the solid and the water occluders. Explicit LOD is
// kept (divergent flow, derivatives undefined here).
float sdfDepthDistanceRay(vec4 clipA, vec4 clipB, sampler2D depthTex, vec2 uv) {
    vec2 cuv = clamp(uv, vec2(0.0), vec2(1.0));
    float raw = textureLod(depthTex, cuv, 0.0).r;
    if (raw >= 1.0) return 1e5;
    float denom = raw * clipB.w - clipB.z;
    if (abs(denom) < 1e-8) return 1e5;
    float t = (clipA.z - raw * clipA.w) / denom;
    if (t < 0.0) return 1e5;
    return t;
}

// World -> local through the generic SdfModel (sdf_model.glsl): inverse TRS.
// Returns the local point; outScale carries the conservative local->world
// distance scale so sphere tracing never oversteps.
vec3 sdfWorldToLocal(vec3 wpos, SdfInstance inst, out float outScale) {
    return sdfModelToLocal(sdfModelFromInstance(inst), wpos, outScale);
}

// Resolve the shared wind field at one vegetation instance into its local XZ
// direction and clamped lean angle. The march loop and normal construction
// cache this per instance so windSVF runs once per candidate/ray instead of
// once per SDF sample.
void sdfResolveVegetationWind(SdfInstance inst, SdfDefinition def, float time,
                              out vec2 windDirL, out float windAmp) {
    windDirL = vec2(0.0);
    windAmp = 0.0;
    if (def.prim != SDF_PRIM_GRASS && def.prim != SDF_PRIM_LEAF_CLUSTER &&
        def.prim != SDF_PRIM_PITCH_GRASS) return;
    vec3 w = windSVF(inst.position, time);
    vec2 w2 = vec2(w.x, w.z);
    float speed = length(w2);
    float maxLean;
    float gain;
    if (def.prim == SDF_PRIM_PITCH_GRASS) {
        sdfPitchGrassWind(def.params1, maxLean, gain);
    } else {
        maxLean = def.params1.x;
        gain = def.params1.y;
    }
    maxLean = clamp(maxLean, 0.0, 1.2);
    gain = max(gain, 0.0);
    windAmp = min(speed * gain, maxLean);
    if (speed > 1e-4) {
        mat3 R = sdfEulerMat(inst.rotation);
        vec3 wl = transpose(R) * vec3(w2.x, 0.0, w2.y);
        vec2 l2 = vec2(wl.x, wl.z);
        float len = length(l2);
        if (len > 1e-5) windDirL = l2 / len;
    }
}

float sdfEvalInstance(vec3 wpos, SdfInstance inst, SdfDefinition def,
                      SdfMaterial mat, float time, float lodT,
                      vec2 grassWindL, float grassWindAmp) {
    // lodT = ray distance of this sample (== t at the call site): drives the
    // C3 distance-tiered noise LOD. grassWindL/grassWindAmp arrive
    // precomputed (march: per-ray cache; normals: computed once per hit) so
    // the evaluator performs no wind-field sample for grass. Non-grass
    // callers pass vec2(0.0)/0.0 (ignored).
    // Every primitive is evaluated in the local frame supplied by its
    // SdfModel; the smoke primitive marches inside that frame and never
    // performs any transform itself.
    float ds;
    vec3 q = sdfWorldToLocal(wpos, inst, ds);
    if (def.prim == SDF_PRIM_TEXT_GLYPH) {
        // Text returns an exact world-unit distance from its two anisotropic
        // terms, so it bypasses the generic `d * ds` min-axis conversion.
        vec3 axisScale = vec3(
            max(inst.scale, 1e-4) * max(inst.radiusScale, 1e-4),
            max(inst.scale, 1e-4) * max(inst.heightScale, 1e-4),
            max(inst.scale, 1e-4) * max(inst.radiusScale, 1e-4));
        uint glyphIndex = inst.glyphIdx;
        return (glyphIndex < uint(sdfGlyphs.length()))
            ? sdTextGlyph(q, sdfGlyphs[glyphIndex], def.params0.x, axisScale, sdfGlyphAtlas)
            : 1e5;
    }
    if (def.prim == SDF_PRIM_SMOKE) {
        return smokeMarchSDF(q, def, time) * ds;
    }
    if (def.prim == SDF_PRIM_GRASS) {
        return sdGrassPatch(q, def.params0, def.params1, inst.seed, time,
                            lodT, grassWindL, grassWindAmp) * ds;
    }
    if (def.prim == SDF_PRIM_LEAF_CLUSTER) {
        return sdLeafCluster(q, def.params0, def.params1, inst.seed, time,
                             lodT, ds, grassWindL, grassWindAmp) * ds;
    }
    if (def.prim == SDF_PRIM_PITCH_GRASS) {
        return sdPitchGrassPatch(q, def.params0, def.params1, inst.seed,
                                 time, lodT, grassWindL, grassWindAmp) * ds;
    }
    // Optional repeat before primitive eval (SDF_DEFORM_REPEAT): period from
    // params1.xyz.
    uint deform = def.deformFlags;
    if ((deform & SDF_DEFORM_REPEAT) != 0u) {
        q = opRepeat(q, abs(def.params1.xyz));
    }
    float d = sdfPrimitive(q, def.prim, def.params0, def.params1);
    // Deformation runs in canonical flame space (flame ~3.2 units tall) so
    // waviness/spike SIZE stays constant under instance scaling; in raw
    // local units an x32 flame would get x32-stretched blobby features.
    // (Offsets stay in local units, consistent with d.)
    vec3 qn = q;
    float hhn = 3.2;
    // C3(3): distance-tiered noise LOD (uniform-driven, default conservative:
    // sdfLodFar <= 0 means 1e5, i.e. never skip — the pre-LOD march). Beyond
    // the tier the flame deform/spike noise AND the wind-lean sample feeding
    // it are skipped; the undeformed primitive distance is already a valid
    // (larger, safer) sphere-tracing bound, so far steps only get longer.
    float lodFarC3 = (sdfParams.sdfLodFar > 0.0) ? sdfParams.sdfLodFar : 1e5;
    bool farLod = lodT > lodFarC3;
    if (def.prim == SDF_PRIM_FLAME) {
        float hh = max(def.params0.y, 1e-3);
        qn = q * (3.2 / hh);
        // Shared-field flame lean: displace the canonical flame domain by
        // the world-space field (XZ) at the instance position on the SDF
        // clock, so both sdfFlameDeform and sdfFlameSpikes below sample
        // wind-bent input and flames lean downwind. Gain 0.05 canonical
        // units per (m/s), scaled by (0.25 + turbulence) so the response
        // tracks the existing turbulence setting (rise is a scroll rate, not
        // a displacement gain, and is left untouched); clamped to +/-0.5 so
        // tornado cores cannot throw samples out of the grid. Evaluated only
        // when a consumer below is active (deform bit or spikes), mirroring
        // their exact conditions, so undeformed flames pay zero extra ALU.
        // NaN-safe: windSVF is NaN-safe and the clamp bounds the shift.
        // Far LOD adds one more gate: with no consumer active out there the
        // wind sample is skipped entirely.
        float spkAmp = max(def.params1.y, 0.0);
        if ((((deform & SDF_DEFORM_NOISE) != 0u) || (spkAmp > 0.001)) && !farLod) {
            float turbResp = 0.25 + clamp(mat.turbulence, 0.0, 2.0);
            vec3 wfFire = windSVF(wpos, time);
            vec2 fireLean = clamp(wfFire.xz * (0.05 * turbResp), vec2(-0.5), vec2(0.5));
            qn.x += fireLean.x;
            qn.z += fireLean.y;
        }
    }
    // Procedural deformation offsets (noise + spikes) are not metric: adding
    // them can push |grad d| above 1 by roughly (deform amplitude / feature
    // size), so the returned distance may overestimate the true distance and
    // sphere tracing would skip through the field. Flag every deformed
    // definition and compensate below; the undeformed path is unchanged.
    bool deformed = false;
    if (((deform & SDF_DEFORM_NOISE) != 0u) && !farLod) {
        float turb = mat.turbulence;
        float rise = mat.riseSpeed;
        d += sdfFlameDeform(qn, time, inst.seed, turb, rise);
        deformed = true;
    }
    if (def.prim == SDF_PRIM_FLAME) {
        // Tapered-flame spikes (params1.y = amplitude, .z = frequency):
        // ridged tongues over the smooth capsule; 0 = rounded capsule.
        float spk = max(def.params1.y, 0.0);
        if ((spk > 0.001) && !farLod) {
            d += sdfFlameSpikes(qn, hhn, inst.seed, def.params1.z, spk);
            deformed = true;
        }
    }
    // Conservative Lipschitz compensation for noise/spike-deformed fields:
    // halve the canonical distance so the world distance (d * ds) can no
    // longer overestimate the true distance by more than the deform gain.
    // A uniform factor cancels in sdfSurfaceNormal (normalize), so shading
    // is unaffected; only the march step bound becomes conservative.
    // Kept ONLY where the LOD still deforms (deformed is false on the far
    // path, so far samples march the undeformed bound with full steps).
    if (deformed) {
        d *= 0.5;
    }
    return d * ds;
}

vec3 sdfSurfaceNormal(vec3 p, SdfInstance inst, SdfDefinition def,
                      SdfMaterial mat, float time, float e, float lodT) {
    // Tetrahedral 4-tap (near path, H7): unchanged gradients, plus the
    // vegetation wind resolved once for all four taps.
    vec2 gwl = vec2(0.0);
    float gwa = 0.0;
    sdfResolveVegetationWind(inst, def, time, gwl, gwa);
    vec3 k0 = vec3(1.0, -1.0, -1.0);
    vec3 k1 = vec3(-1.0, -1.0, 1.0);
    vec3 k2 = vec3(-1.0, 1.0, -1.0);
    vec3 k3 = vec3(1.0, 1.0, 1.0);
    float f0 = sdfEvalInstance(p + k0 * e, inst, def, mat, time, lodT, gwl, gwa);
    float f1 = sdfEvalInstance(p + k1 * e, inst, def, mat, time, lodT, gwl, gwa);
    float f2 = sdfEvalInstance(p + k2 * e, inst, def, mat, time, lodT, gwl, gwa);
    float f3 = sdfEvalInstance(p + k3 * e, inst, def, mat, time, lodT, gwl, gwa);
    vec3 n = k0 * f0 + k1 * f1 + k2 * f2 + k3 * f3;
    float l = length(n);
    return (l > 1e-9) ? (n / l) : vec3(0.0, 1.0, 0.0);
}

// H7 far path: 3-tap forward difference reusing the hit-step dBest as the
// center tap (3 new evals instead of 4; 4 SDF evals per hit incl. the march
// step, vs 5 before). Selected beyond sdfLodNear; downstream shading only
// consumes the returned normal.
vec3 sdfSurfaceNormalFD(vec3 p, SdfInstance inst, SdfDefinition def,
                        SdfMaterial mat, float time, float e, float dC, float lodT) {
    vec2 gwl = vec2(0.0);
    float gwa = 0.0;
    sdfResolveVegetationWind(inst, def, time, gwl, gwa);
    float fx = sdfEvalInstance(p + vec3(e, 0.0, 0.0), inst, def, mat, time, lodT, gwl, gwa);
    float fy = sdfEvalInstance(p + vec3(0.0, e, 0.0), inst, def, mat, time, lodT, gwl, gwa);
    float fz = sdfEvalInstance(p + vec3(0.0, 0.0, e), inst, def, mat, time, lodT, gwl, gwa);
    vec3 n = vec3(fx - dC, fy - dC, fz - dC);
    float l = length(n);
    return (l > 1e-9) ? (n / l) : vec3(0.0, 1.0, 0.0);
}

float sdfProjDepth(vec3 ro, vec3 rd, float t) {
    vec4 c = ubo.viewProjection * vec4(ro + rd * t, 1.0);
    if (c.w <= 1e-6) return 0.0;
    return clamp(c.z / c.w, 0.0, 1.0);
}

// Gold tracer shading for one analytic bullet sphere. All inputs are in the
// smoke's LOCAL frame (the hit comes from the local-frame ray test above), so
// the directional light converts through the same packed rotation. Returns
// the lit gold color; the caller composites it with the front-to-back
// accumulation at the exact hit depth.
vec3 smokeTracerColor(vec3 hp, vec3 rdL, vec3 centerL, float radius) {
    vec3 bN = (hp - centerL) / max(radius, 1e-4);
    vec3 tang = normalize(abs(bN.y) < 0.99 ? cross(bN, vec3(0.0, 1.0, 0.0)) : cross(bN, vec3(1.0, 0.0, 0.0)));
    float e0 = sdfNoise(hp * 2.0 + centerL);
    float e1 = sdfNoise(hp * 2.0 + centerL + vec3(4.7));
    // Normal distortion gain is widget-controlled: guard the normalize
    // so a cancelling perturbation can never divide by zero.
    vec3 bNp = bN + (tang * (e0 - 0.5) + cross(bN, tang) * (e1 - 0.5))
                    * max(smokeGpu.tuning.goldNormalDistort, 0.0);
    vec3 bNt = (dot(bNp, bNp) > 1e-12) ? normalize(bNp) : bN;
    float pat = sdfNoise(hp * max(smokeGpu.tuning.goldPatternScale, 0.0) + centerL);
    vec3 V = -normalize(rdL);
    vec3 L = normalize(smokeDirToLocal(-normalize(ubo.lightDirection)));
    float dif = max(dot(bNt, L), 0.0);
    // Guarded half-vector: L + V degenerates when the view direction
    // is (anti)parallel to the light. The base is clamped to [0,1]
    // so the power argument can never go negative; a non-positive
    // specular power disables the lobe instead of hitting pow(0, 0).
    vec3 H = L + V;
    float hl = length(H);
    float specDot = (hl > 1e-4) ? clamp(dot(bNt, H / hl), 0.0, 1.0) : 0.0;
    float specPower = smokeGpu.tuning.goldSpecPower;
    float spec = (specPower > 1e-3) ? pow(specDot, specPower) : 0.0;
    float fres = pow(clamp(1.0 - max(dot(bNt, V), 0.0), 0.0, 1.0), 3.0);
    vec3 gold = mix(smokeGpu.tuning.goldDeep, smokeGpu.tuning.goldBright,
                    clamp(pat * 0.65 + fres * smokeGpu.tuning.goldFresnelBoost, 0.0, 1.0));
    return gold * (ubo.lightColor * (0.25 + 0.9 * dif)
                   + vec3(1.0, 0.72, 0.25) * smokeGpu.tuning.goldWarmFloor)
         + ubo.lightColor * spec * smokeGpu.tuning.goldSpecStrength;
}

void main() {
    if (fragContainerIndex < 0 || fragContainerIndex >= sdfContainers.length()) discard;
    SdfContainer cont = sdfContainers[fragContainerIndex];
    vec3 bMin = cont.boundsMin;
    vec3 bMax = cont.boundsMax;
    uvec3 dim = uvec3(max(cont.resX, 1u), max(cont.resY, 1u), max(cont.resZ, 1u));
    uint cellBase = cont.cellStart;
    // NOTE: gridInfo.w (global index start) is already baked into each
    // cell's offset by flatten(); it must NOT be added again here.

    vec3 ro = ubo.viewPosition;
    // Ray-cast quality (Settings: SDF raycast pixel size): cast ONE ray per
    // raycastPixelSize x raycastPixelSize screen-pixel block (the block
    // center), so the SDF output is pixelated; 1 = one ray per pixel. The
    // proxy cubes still rasterize at full resolution, so the per-pixel
    // hardware depth test against the pre-loaded solid depth stays exact.
    vec2 rayUV = gl_FragCoord.xy * sdfParams.invScreenSize;
    if (sdfParams.raycastPixelSize > 1.5) {
        vec2 blockPx = (floor(gl_FragCoord.xy / sdfParams.raycastPixelSize) + 0.5)
                     * sdfParams.raycastPixelSize;
        rayUV = blockPx * sdfParams.invScreenSize;
    }
    vec4 rayFar = ubo.invViewProjection * vec4(rayUV * 2.0 - 1.0, 1.0, 1.0);
    if (abs(rayFar.w) < 1e-8) discard;
    vec3 rd = normalize(rayFar.xyz / rayFar.w - ro);

    float tEnter, tExit;
    if (!sdfRayAabb(ro, rd, bMin, bMax, tEnter, tExit)) discard;
    tEnter = max(tEnter, 0.0);

    // Depth-clamp against the opaque scene (binding 7) and the water surface
    // (binding 9) at the marched ray's screen position (the block center when
    // pixelated): the SDF task waits on tlSolid/tlWater, after which both
    // depths are in SHADER_READ_ONLY_OPTIMAL, so sampling here is race-free.
    // H5: the clip-space ray (clipA/clipB, two VP matvecs hoisted out of the
    // taps) replaces up to two extra invVP reconstructs; solid taps first and
    // a solid-only occlude skips the water tap entirely (water can only shrink
    // the exit, never lift it). Fully occluded rays discard; partially
    // occluded rays march only to the occluder.
    vec4 clipA = ubo.viewProjection * vec4(ro, 1.0);
    vec4 clipB = ubo.viewProjection * vec4(rd, 0.0);
    float solidD = sdfDepthDistanceRay(clipA, clipB, sdfSceneDepth, rayUV);
    if (tEnter >= min(tExit, solidD)) discard;
    float occlD = solidD;
    if (sdfParams.waterDepthEnabled > 0.5) {
        occlD = min(occlD, sdfDepthDistanceRay(clipA, clipB, sdfWaterDepth, rayUV));
    }
    tExit = min(tExit, occlD);
    if (tEnter >= tExit) discard;

    // March counters (profiling): this invocation will march, so it counts as
    // one ray. The gate is uniform across the draw (L14 push constant);
    // disabled => no atomics.
    bool sdfProf = (sdfProfiler.profilerEnabled != 0u);
    if (sdfProf) atomicAdd(sdfCounters[0], 1u);

    // Dithered march start (up to an eighth of a noise wavelength): breaks
    // the coherent per-pixel step phase that drew dashed rings along cloud
    // silhouettes (each ray entered the volume at the same step offset).
    // Scaled by the noise wavelength so small/flame scenes stay unaffected.
    if ((cont.flags & SDF_CONTAINER_TEXT) == 0u) {
        float wlJ = 1.0 / clamp(smokeGpu.tuning.noiseScale, 0.001, 0.5);
        float jU = float(sdfHashU(uvec3(uvec2(gl_FragCoord.xy), 7u))) * (1.0 / 4294967295.0);
        tEnter += jU * 0.125 * wlJ;
    }

    // March params from SdfParamsUBO (canonical std140 block, natural
    // fields). Zero-filled UBO -> safe defaults.
    int maxSteps = int(sdfParams.maxSteps + 0.5);
    if (maxSteps <= 0) maxSteps = 64;
    maxSteps = min(maxSteps, SDF_MAX_STEPS_HARD);
    float safety = sdfParams.safety;
    if (safety <= 0.0) safety = 0.7;
    safety = clamp(safety, 0.1, 1.0);
    float eps = sdfParams.epsilon;
    if (eps <= 0.0) eps = 0.01;
    float opacityThresh = sdfParams.earlyTerm;
    if (opacityThresh <= 0.0) opacityThresh = 0.99;
    opacityThresh = clamp(opacityThresh, 0.01, 1.0);
    float minStep = sdfParams.minStep;
    if (minStep <= 0.0) minStep = 0.05;
    float maxStep = sdfParams.maxStep;
    if (maxStep <= 0.0) maxStep = 1.0;
    maxStep = max(maxStep, minStep);
    // H3 (perf report 28): tier-1 far-reject bound — the exact CPU-scanned
    // maximum of |turbulence| over the merged materials (sdfParams.maxTurbulence,
    // re-scanned on structural rebuilds, reused on material-only patches).
    // maxStep + 0.1 + bound accepts everything the per-material skipR test
    // accepts, so tier-1 rejects with NO material fetch and tier-2 runs the
    // exact test after the fetch. length() is kept (never a squared compare:
    // fl(s*s) rounding can flip the boundary decision).
    float tierSkipH3 = maxStep + 0.1 + abs(sdfParams.maxTurbulence);
    float time = sdfParams.time;
    uint renderMode = sdfParams.renderMode; // 0 surface,1 volume,2 emissive,3 transparent
    uint debugFlags = sdfParams.debugFlags;
    bool debugView = (debugFlags & 1u) != 0u;

    vec3 cellSize = max((bMax - bMin) / vec3(dim), vec3(1e-6));
    float containerH = max(bMax.y - bMin.y, 1e-6);
    int nInstances = sdfInstances.length();
    int nDefs = sdfDefinitions.length();
    int nMats = sdfMaterials.length();
    int nCells = sdfGridCells.length();
    int nIndices = sdfGridIndices.length();

    float t = tEnter;
    float trans = 1.0;
    vec3 accum = vec3(0.0);
    float tFirst = -1.0;
    float tDepthAccum = 0.0; // transmittance-weighted ray distance (flame centroid)
    int steps = 0;
    int hits = 0;          // steps where >=1 candidate SDF was evaluated
    float minAbsD = 1e5;   // closest approach to any flame surface this ray
    // Last-sample smoke metrics (§24 debug views 1-9).
    float dbgSmokeSDF = 1e5;
    float dbgSmokeDens = 0.0;
    float dbgSmokeBullet = 1e5;
    float dbgSmokeTunnel = 0.0;
    float dbgSmokePress = 0.0;
    float dbgSmokeWave = 0.0;
    float dbgSmokeTurb = 0.0;
    float dbgSmokeWake = 0.0;
    float dbgSmokeFinal = 0.0;
    float dbgSmokeLight = 0.0;
    float dbgSmokeHeat = 0.0;
    float dbgSmokeSampled = 0.0; // 1 once a field sample was collected
    // Peak-density tracker: field debug views (2,4-9,11) report the sample
    // that contributed most, NOT the last sub-loop sample (which sits at
    // the far exit in thin air and would read ~0 for every ray). SDF views
    // (1,3) instead track closest approach (min over samples).
    float dbgPeakD = -1e30;
    bool hit = false;
    float hitT = tEnter;
    vec3 hitColor = vec3(0.0);
    // Two-phase smoke resolve: set once the volume's thickness has been
    // measured and shaded, so later contacts march through without
    // double-counting while fire ahead still accumulates.
    bool smokeResolved = false;
    // (Grass wind-lean cache retired with SDF grass.)

    // H4: visible tracer round, CPU-compacted. refreshTracerLocked() packs the
    // single live round (single-flight auto-XOR-manual guarantees at most one
    // live head-on-path bullet) into smokeGpu.tracerSphere (smoke-local head
    // xyz + radius w) / tracerMeta.x (valid), so the fragment tests ONE sphere
    // instead of looping 8 bullets through smokeBulletState. Tracer-off and
    // analytic-miss pixels pay one cached load + uniform branch and zero bullet
    // ALU; the local-frame transforms below run only while a round is live.
    // Exact ray/sphere root keeps the banding-free hit distance, and the gold
    // shading path (smokeTracerColor) is unchanged. The per-step re-tests
    // below stay single `bestT` compares (untouched).
    //
    // The round is packed in the smoke instance's LOCAL frame, so the test
    // runs there through the transform packed in the smoke SSBO — world
    // camera coordinates and local bullet coordinates must never meet (that
    // mismatch put the tracer at the world origin offset, not at the smoke).
    // Shading converts the local normal/view/sun through the same rotation.
    float bestT = 1e5;
    vec3 bestC = vec3(0.0);
    float bestR = 0.0;
    vec3 roL = vec3(0.0);
    vec3 rdL = vec3(0.0, 0.0, 1.0);
    float aL = 1.0;
    if ((smokeGpu.tracerActive > 0.5) && (smokeGpu.tracerMeta.x > 0.5)) {
        roL = smokeWorldToLocal(ro);
        rdL = smokeDirToLocal(rd);
        aL = max(dot(rdL, rdL), 1e-12); // 1 for the unit-scale smoke bomb
        // One sphere, bullet's own radius (CPU-floored at 0.3, re-guarded here).
        vec3 head = smokeGpu.tracerSphere.xyz;
        float radius = max(smokeGpu.tracerSphere.w, 0.3);
        vec3 oc = roL - head;
        float bq = dot(oc, rdL);
        float cq = dot(oc, oc) - radius * radius;
        float disc = bq * bq - aL * cq;
        if (disc > 0.0) {
            float tHit = (-bq - sqrt(disc)) / aL;
            if (tHit > 0.0) {
                bestT = tHit;
                bestC = head;
                bestR = radius;
            }
        }
    }

    // Small per-ray vegetation wind cache (4 most recently evaluated instance
    // indices): grass/leaf evaluation needs the shared wind field, and the
    // same candidate patch is evaluated on many consecutive march steps.
    uint vegWindIdx[4] = uint[4](0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu);
    vec2 vegWindDir[4] = vec2[4](vec2(0.0), vec2(0.0), vec2(0.0), vec2(0.0));
    float vegWindAmp[4] = float[4](0.0, 0.0, 0.0, 0.0);
    uint vegWindNext = 0u;

    for (int i = 0; i < SDF_MAX_STEPS_HARD; i++) {
        if (i >= maxSteps || t > tExit) break;
        steps = i + 1;
        if (sdfProf) atomicAdd(sdfCounters[1], 1u);
        vec3 p = ro + rd * t;

        // Analytic tracer hit (sphere test above): stop at the exact
        // ray/sphere entry and shade the gold round attenuated by the smoke
        // accumulated so far (front-to-back correct via trans). The in-volume
        // resolve checks below catch the cases where a march step jumps over
        // bestT in one iteration.
        if (bestT < 1e4 && t >= bestT) {
            outColor = vec4(accum + trans * smokeTracerColor(roL + rdL * bestT, rdL, bestC, bestR), 1.0);
            gl_FragDepth = sdfProjDepth(ro, rd, bestT);
            return;
        }

        vec3 fpos = clamp((p - bMin) / cellSize, vec3(0.0), vec3(dim) - vec3(1e-4));
        ivec3 cell = clamp(ivec3(floor(fpos)), ivec3(0), ivec3(dim) - ivec3(1));
        vec3 cellMin = bMin + vec3(cell) * cellSize;
        vec3 cellMax = cellMin + cellSize;
        vec3 tMaxV = vec3(
            (abs(rd.x) > 1e-12) ? (((rd.x > 0.0) ? cellMax.x : cellMin.x) - p.x) / rd.x : 1e5,
            (abs(rd.y) > 1e-12) ? (((rd.y > 0.0) ? cellMax.y : cellMin.y) - p.y) / rd.y : 1e5,
            (abs(rd.z) > 1e-12) ? (((rd.z > 0.0) ? cellMax.z : cellMin.z) - p.z) / rd.z : 1e5);
        float dtCell = max(min(min(tMaxV.x, tMaxV.y), tMaxV.z), 0.0);

        uint lin = uint((cell.z * int(dim.y) + cell.y) * int(dim.x) + cell.x);
        uint cellAddr = cellBase + lin;
        uint coff = 0u, ccnt = 0u;
        if (cellAddr < uint(nCells)) {
            // Cell offsets are already global (flatten() rebases each
            // container's cells into the shared index buffer); adding
            // indexBase again would double-count and read out of range,
            // silently emptying every non-first container.
            coff = sdfGridCells[cellAddr].offset;
            ccnt = sdfGridCells[cellAddr].count;
        }
        if (ccnt == 0u) {
            // Empty-space skipping: one DDA jump to the cell exit, with a
            // guaranteed minimum progress. A ray sitting exactly on a cell
            // boundary face (dtCell == 0 there) would otherwise advance only
            // the 1e-4 epsilon per iteration and never leave the boundary
            // cell inside the step budget — that froze every ray leaving the
            // camera's cell through the boundary planes (the half-screen
            // "no smoke" cross artifact when the camera sits on a grid wall).
            t = t + max(dtCell, minStep) + 1e-4;
            continue;
        }
        if (sdfProf) atomicAdd(sdfCounters[2], 1u);

        uint n = min(ccnt, SDF_MAX_CANDIDATES);
        float dBest = 1e5;
        float dMin = 1e5;
        float nearestBox = 1e5; // distance to the closest rejected AABB
        SdfInstance bestInst;
        SdfDefinition bestDef;
        SdfMaterial bestMat;
        bool haveBest = false;
        // C3(1): bounded nearest-N selection. Phase 1 records the AABB
        // distance + instance index of every passing candidate in grid order
        // (no SDF eval yet); phase 2 evaluates at most 4 through the full
        // evaluator. nCand <= 4 keeps grid order — close-up pixel-identical
        // including subtraction folds, whose sequential combine is order
        // sensitive; larger sets evaluate the 4 nearest by AABB distance
        // (far-field tolerance covers the culled tail).
        float candOb[8];
        uint candIdx[8];
        uint nCand = 0u;
        for (uint k = 0u; k < SDF_MAX_CANDIDATES; k++) {
            if (k >= n) break;
            uint gAddr = coff + k;
            if (gAddr >= uint(nIndices)) break;
            uint ii = sdfGridIndices[gAddr];
            if (ii >= uint(nInstances)) continue;
            SdfInstance inst = sdfInstances[ii];
            uint di = inst.defIdx;
            uint mi = inst.matIdx;
            if (di >= uint(nDefs) || mi >= uint(nMats)) continue;
            vec3 oq = max(max(inst.boundsMin - p, p - inst.boundsMax), vec3(0.0));
            float ob = length(oq); // exact distance to the instance AABB
            // H3 (perf report 28) tier-1: beyond the CPU-scanned bound no
            // material could accept, so reject with NO material fetch (far
            // rejects, the common case, skip a ~100 B material SSBO load).
            if (ob > tierSkipH3) {
                nearestBox = min(nearestBox, ob); // conservative advance source
                continue;
            }
            SdfMaterial m0 = sdfMaterials[mi];
            float skipR = maxStep + 0.1 + abs(m0.turbulence);
            if (ob > skipR) {
                nearestBox = min(nearestBox, ob); // conservative advance source
                continue;
            }
            SdfDefinition dd = sdfDefinitions[di];
            candOb[nCand] = ob;
            candIdx[nCand] = ii;
            nCand++;
        }
        // Order the at-most-4 evaluations: grid order when nothing is culled,
        // increasing AABB distance otherwise (4-wide insertion selection over
        // at most 8 recorded candidates; static bounds, function-local
        // arrays only).
        uint evalIdx[4];
        uint nEval = min(nCand, 4u);
        if (nCand <= 4u) {
            for (uint s = 0u; s < 4u; s++) {
                if (s >= nEval) break;
                evalIdx[s] = candIdx[s];
            }
        } else {
            float evalOb[4];
            uint nSel = 0u;
            for (uint c = 0u; c < 8u; c++) {
                if (c >= nCand) break;
                uint pos = nSel;
                for (uint s = 0u; s < 4u; s++) {
                    if (s >= nSel) break;
                    if (candOb[c] < evalOb[s]) { pos = s; break; }
                }
                if (pos >= 4u) continue;
                if (nSel < 4u) nSel++;
                for (int s = 3; s >= 0; s--) {
                    if (s <= int(pos)) break;
                    if (uint(s) < nSel) {
                        evalOb[uint(s)] = evalOb[uint(s) - 1u];
                        evalIdx[uint(s)] = evalIdx[uint(s) - 1u];
                    }
                }
                evalOb[pos] = candOb[c];
                evalIdx[pos] = candIdx[c];
            }
        }
        for (uint s = 0u; s < 4u; s++) {
            if (s >= nEval) break;
            uint ii = evalIdx[s];
            SdfInstance inst = sdfInstances[ii];
            SdfDefinition dd = sdfDefinitions[inst.defIdx];
            SdfMaterial m0 = sdfMaterials[inst.matIdx];
            if (sdfProf) atomicAdd(sdfCounters[3], 1u);
            vec2 wl = vec2(0.0);
            float wa = 0.0;
            if (dd.prim == SDF_PRIM_GRASS || dd.prim == SDF_PRIM_LEAF_CLUSTER ||
                dd.prim == SDF_PRIM_PITCH_GRASS) {
                bool windHit = false;
                for (int c = 0; c < 4; ++c) {
                    if (vegWindIdx[c] == ii) {
                        wl = vegWindDir[c];
                        wa = vegWindAmp[c];
                        windHit = true;
                        break;
                    }
                }
                if (!windHit) {
                    sdfResolveVegetationWind(inst, dd, time, wl, wa);
                    uint wslot = vegWindNext & 3u;
                    vegWindNext++;
                    vegWindIdx[wslot] = ii;
                    vegWindDir[wslot] = wl;
                    vegWindAmp[wslot] = wa;
                }
            }
            float d = sdfEvalInstance(p, inst, dd, m0, time, t, wl, wa);
            if (!haveBest) { dBest = d; haveBest = true; }
            // C2 (report 27): plain-union fast path — plain
            // union provably reduces to min() (sdfCombine falls through to
            // opUnion; smoothK is only read by the SMOOTH_* arms), so union
            // combines cost one min. Other ops keep the 6-way dispatch.
            // skipR/nearestBox/haveBest ordering untouched.
            else if (dd.op == SDF_OP_UNION) { dBest = min(dBest, d); }
            // M4 (perf report 28): smoothK unpack+clamp runs only off the
            // union path (union keeps min(); identical values where read).
            else { float kk = clamp(sdfUnpackSmoothK(dd), 0.0, 2.0); dBest = sdfCombine(dBest, d, dd.op, kk); }
            if (d < dMin) { dMin = d; bestInst = inst; bestDef = dd; bestMat = m0; }
        }
        if (!haveBest) {
            // Every candidate was out of bounds: advance by the conservative
            // distance to the nearest instance AABB (bounded by the DDA cell
            // exit) instead of by the cell exit alone. The old full-cell jump
            // could overshoot a smoke volume whose bounds are inside a huge
            // cell, and on an exact cell-boundary start it froze the march
            // (dtCell == 0 -> no progress within the step budget), producing
            // the crossed half-plane holes. The max(..., minStep) keeps a
            // guaranteed minimum advance in every case.
            float jump = min(max(dtCell, 0.0), max(nearestBox, minStep));
            t = t + max(jump, minStep) + 1e-4;
            continue;
        }
        hits++;
        minAbsD = min(minAbsD, abs(dBest));

        // Surface mode (or any mode hitting the zero crossing): shade opaque
        // hit. Solid smoke shapes (Sphere/Cube) are opaque bodies in every
        // render mode.
        bool smokeSolid = (bestDef.prim == SDF_PRIM_SMOKE) &&
                          (smokeGpu.tuning.shape > 0.5);
        // Text is an opaque surface in every render mode: the volumetric modes
        // belong to the fire/smoke effect path, not to typography. SDF
        // vegetation surfaces are opaque too (grass/leaves are geometry, not
        // fire/smoke volumes) even while the generic renderer runs in Volume
        // mode for the active scene.
        bool textSolid = (bestDef.prim == SDF_PRIM_TEXT_GLYPH);
        bool pitchSolid = (bestDef.prim == SDF_PRIM_PITCH_GRASS);
        bool vegSolid = (bestDef.prim == SDF_PRIM_GRASS ||
                         bestDef.prim == SDF_PRIM_LEAF_CLUSTER || pitchSolid);
        // The pitch turf has millimetre-scale blades; the global fire/smoke
        // epsilon (1 cm) would inflate/skip them. Use a primitive-specific
        // hit threshold tied to the blade radius.
        float hitEps = pitchSolid
            ? min(eps, clamp(max(bestDef.params1.x, 0.0005) * 0.6,
                             0.0008, 0.0018))
            : eps;
        if (dBest < hitEps && (renderMode == 0u || renderMode == 3u || smokeSolid ||
                               textSolid || vegSolid)) {
            if (sdfProf) atomicAdd(sdfCounters[4], 1u);
            float e = pitchSolid
                ? max(hitEps * 0.75, 0.0007)
                : max(eps * 2.0, 0.004);
            // H7: tiered normal reconstruction on the C3 distance uniforms
            // (sdfLodNear <= 0 disables the tier: always tetrahedral).
            float lodNearH7 = (sdfParams.sdfLodNear > 0.0) ? sdfParams.sdfLodNear : 1e5;
            vec3 nn = (t < lodNearH7)
                ? sdfSurfaceNormal(p, bestInst, bestDef, bestMat, time, e, t)
                : sdfSurfaceNormalFD(p, bestInst, bestDef, bestMat, time, e, dBest, t);
            vec3 L = -normalize(ubo.lightDirection);
            float ndl = max(dot(nn, L), 0.0);
            vec3 sdfSunAtmo = atmosphereSunAttenuation(L, p.y);
            if (sky.cloudsEnabled != 0u)
                sdfSunAtmo *= (1.0 - cloudShadowAt(p));
            float alpha = clamp(bestMat.opacity, 0.0, 1.0);
            if (vegSolid) {
                float dLocalShade;
                vec3 qLocalShade = sdfWorldToLocal(p, bestInst, dLocalShade);
                vec3 baseCol;
                float paintMix = 0.0;
                if (pitchSolid) {
                    baseCol = sdfVegPitchGrassColor(
                        qLocalShade, bestDef, bestInst, bestMat,
                        ubo.foliageTint, ubo.foliageTintStrength, paintMix);
                } else if (bestDef.prim == SDF_PRIM_GRASS) {
                    baseCol = sdfVegGrassColor(qLocalShade, bestDef, bestInst,
                                               bestMat, ubo.foliageTint,
                                               ubo.foliageTintStrength);
                    // Darker roots, lighter sunlit tips: reads as blades
                    // instead of a flat monochrome tube.
                    float yN = clamp(qLocalShade.y / max(bestDef.params0.y, 0.05),
                                     0.0, 1.0);
                    baseCol *= mix(vec3(0.58, 0.68, 0.52),
                                   vec3(1.12, 1.10, 0.94),
                                   smoothstep(0.0, 0.90, yN));
                } else {
                    baseCol = sdfVegLeafColor(qLocalShade, bestDef, bestInst,
                                              bestMat, ubo.foliageTint,
                                              ubo.foliageTintStrength);
                }
                float back = max(dot(-L, nn), 0.0);
                vec3 lightC = max(ubo.lightColor, vec3(0.0)) * sdfSunAtmo;
                vec3 lit;
                if (pitchSolid) {
                    // Turf / painted-line response: roughness-aware Blinn
                    // lobe blended toward a slightly smoother paint sheen,
                    // soft back-scatter and ambient so night/overcast light
                    // still reads the field.
                    vec3 V = -rd;
                    vec3 H = L + V;
                    float hl = length(H);
                    float rough = clamp(bestMat.roughness, 0.05, 1.0);
                    rough = mix(rough, 0.55, clamp(paintMix, 0.0, 1.0));
                    float specPower = mix(6.0, 96.0, 1.0 - rough);
                    float ndh = (hl > 1e-4)
                        ? max(dot(nn, H / hl), 0.0) : 0.0;
                    float spec = pow(ndh, specPower) *
                                 (0.04 + 0.22 * (1.0 - rough));
                    float fres = pow(1.0 - max(dot(nn, V), 0.0), 3.0);
                    lit = baseCol * (0.20 + 0.90 * ndl + 0.18 * back) * lightC
                        + baseCol * 0.14
                        + lightC * (spec * mix(0.35, 0.75, paintMix) +
                                    fres * 0.04) * (0.4 + 0.6 * ndl);
                } else {
                    lit = baseCol * (0.24 + 0.86 * ndl + 0.16 * back) * lightC
                        + baseCol * 0.14;
                }
                hitColor = lit;
                alpha = 1.0;
            } else {
                hitColor = bestMat.baseColor.rgb * (0.2 + ndl) *
                           ubo.lightColor * sdfSunAtmo +
                           bestMat.emission * 0.2;
            }
            if (renderMode == 3u) {
                outColor = vec4(hitColor, alpha);
            } else {
                outColor = vec4(hitColor, 1.0);
            }
            gl_FragDepth = sdfProjDepth(ro, rd, t);
            return;
        }
        // Raw field sign before the volume clamp: negative means the sample
        // is inside a (possibly deformed) primitive. The fire branch uses it
        // for the interior step bound; smoke keeps its own step law.
        bool insideField = (dBest < 0.0);
        if (dBest < hitEps) {
            // Volume/emissive modes treat the interior as dense (no hard surface).
            dBest = hitEps;
        }

        // Scale-aware volumetric stepping (fire path): the SDF distance
        // scale of the closest flame (dsBest ~ its world size) drives both
        // the minimum step and the density softness. Smoke instances take
        // the smoke branch below instead (own step law + density).
        float dsBest = max(bestInst.scale *
                           min(max(bestInst.radiusScale, 1e-3),
                               max(bestInst.heightScale, 1e-3)), 1e-3);
        float wScale = clamp(dsBest, 1.0, 32.0);
        float dt = minStep * wScale;
        float densV = 0.0;
        vec3 emisV = vec3(0.0);
        bool isSmoke = (bestDef.prim == SDF_PRIM_SMOKE);
        // ---- two-phase smoke resolve (volume/emissive modes) ----
        // Phase A measures the smoke depth analytically (exact ray/sphere
        // roots = what a depth march converges to); phase B shades the
        // measured thickness with a fixed-count uniform march. Constant cost
        // per ray: no step-budget exhaustion, no view-dependent landing, so
        // the look no longer tracks the camera. Surface/transparent modes
        // keep the old zero-crossing hit above and never enter here.
        // C1: surface pipelines (SDF_VARIANT 1) serve renderMode 0/3, for
        // which the runtime test below is always false, so the whole smoke
        // resolve is compiled out (no -O needed) and the chain continues at
        // the `if (isSmoke)` test. Generic/volume pipelines keep the full
        // chain; the runtime renderMode read stays the backstop either way.
#if SDF_VARIANT != 1
        if (isSmoke && !smokeSolid && !smokeResolved && renderMode != 0u && renderMode != 3u) {
            float loopDurS = max(smokeGpu.tuning.loopDuration, 1.0);
            float loopTS = smokeLoopT(time, loopDurS);
            vec3 scS = bestInst.position;
            float shapeScaleS = max(bestDef.params0.x, 1.0);
            float seedS = bestInst.seed;
            float densMulS = max(bestMat.density, 0.0) * max(smokeGpu.tuning.densityScale, 0.0);
            float rNowS = smokeGrowthRadius(shapeScaleS, loopTS, max(smokeGpu.tuning.growthDuration, 0.5));
            // Smoke samples and the sun/wind directions live in the shape's
            // local frame; the generic SdfModel provides the mapping.
            SdfModel smokeModel = sdfModelFromInstance(bestInst);
            vec3 windLocalS = sdfModelDirToLocal(smokeModel, vec3(smokeGpu.tuning.wind.x, 0.0, smokeGpu.tuning.wind.y));
            vec3 rdLocalS = sdfModelDirToLocal(smokeModel, rd);
            vec3 sunLocalS = sdfModelDirToLocal(smokeModel, -normalize(ubo.lightDirection));
            // Trigger on analytic containment (not the carved SDF), so the
            // bullet bore can never hide the volume from the resolver.
            float contS = length(p - scS) - rNowS;
            if (contS < eps) {
                vec3 ocS = ro - scS;
                float tcaS = -dot(ocS, rd);
                float ddS = dot(ocS, ocS) - tcaS * tcaS;
                float rrS = rNowS * rNowS;
                float tA0 = tEnter, tA1 = tEnter - 1.0;
                if (ddS < rrS) {
                    float thcS = sqrt(max(rrS - ddS, 0.0));
                    tA0 = max(tcaS - thcS, tEnter);
                    tA1 = min(tcaS + thcS, tExit);
                }
                float loS = max(t, tA0);
                if (tA1 > loS) {
                    // Tracer in front of the first volume sample: shade it
                    // now with the smoke accumulated so far (the uniform
                    // resolve must never step past the round unseen).
                    if (bestT < 1e4 && bestT <= loS) {
                        outColor = vec4(accum + trans * smokeTracerColor(roL + rdL * bestT, rdL, bestC, bestR), 1.0);
                        gl_FragDepth = sdfProjDepth(ro, rd, bestT);
                        return;
                    }
                    // Phase B: fixed-count uniform march across the measured
                    // thickness. Jittered start; each sample shaded with its
                    // marched-in depth (deep mass reads darker, stably).
                    // H6: thickness-tiered sample count — grazing rays take
                    // 4, mid rays 8, deep rays 12 (was: always 12). Thresholds
                    // are in metres of measured thickness; jittered start and
                    // depth shading below are unchanged.
                    float thickS = max(tA1 - loS, 1e-3);
                    int thickSamples = (thickS < 12.0) ? 4 : ((thickS < 60.0) ? 8 : 12);
                    // M12 tier: also honor the settings sample budget
                    // (SdfParamsUBO::smokeSamples, 4..12, default 12). The ray
                    // takes the cheaper of the thickness tier and the budget;
                    // a zero-filled UBO falls back to the 12-sample reference.
                    float smokeN = clamp(sdfParams.smokeSamples, 4.0, 12.0);
                    if (!(smokeN >= 4.0)) smokeN = 12.0;
                    int smokeSamples = min(thickSamples, int(smokeN + 0.5));
                    float dtS = thickS / float(smokeSamples);
                    float jS = float(sdfHashU(uvec3(uvec2(gl_FragCoord.xy), 19u))) * (1.0 / 4294967295.0);
                    float ts = loS + jS * dtS;
                    for (int j = 0; j < 12; ++j) {
                        if (j >= smokeSamples) break;
                        if (ts > tA1) break;
                        // Tracer inside the volume: shade at its exact depth
                        // with only the smoke ahead of it accumulated.
                        // Without this check the resolve (or its early-out)
                        // consumed the whole cloud before the round could be
                        // drawn, hiding the tracer behind its own smoke.
                        if (bestT < 1e4 && ts >= bestT) {
                            outColor = vec4(accum + trans * smokeTracerColor(roL + rdL * bestT, rdL, bestC, bestR), 1.0);
                            gl_FragDepth = sdfProjDepth(ro, rd, bestT);
                            return;
                        }
                        vec3 ps = ro + rd * ts; // world sample along the ray
                        // Local sample in the shape's frame: the evaluator
                        // owns the transform, the smoke module never sees it.
                        float dsS;
                        vec3 qs = sdfWorldToLocal(ps, bestInst, dsS);
                        SmokeSample ssm = smokeSampleDensity(qs, rNowS, shapeScaleS, windLocalS,
                                                             smokeGpu.tuning, time, seedS, densMulS);
                        // Closest-approach views (SDF sign, bullet distance):
                        // min over every sub-sample, ungated.
                        dbgSmokeSDF = min(dbgSmokeSDF, ssm.sdf);
                        dbgSmokeBullet = min(dbgSmokeBullet, ssm.bullet);
                        // Reference field views latch their own peak, ungated
                        // by density: air compression (5), ripple wave (6),
                        // heat (11).
                        dbgSmokePress = max(dbgSmokePress, ssm.pressure);
                        dbgSmokeWave = max(dbgSmokeWave, ssm.wave);
                        dbgSmokeHeat = max(dbgSmokeHeat, ssm.heat);
                        dbgSmokeSampled = 1.0;
                        float densS = ssm.finalD;
                        if (densS > 0.001) {
                            // H6: late opaque samples skip the shade march
                            // (up to 8 shadow taps inside smokeShade) plus the
                            // two exps. The first two samples always shade so
                            // thin tiers still establish color/debug peaks;
                            // the skipped tail carries <= (1 - earlyTerm) of
                            // transmittance (<= 1% at defaults).
                            if (j >= 2 && (1.0 - trans) >= opacityThresh) break;
                            float ltSm = 1.0;
                            vec3 emisS = smokeShade(qs, rdLocalS, rNowS, shapeScaleS, windLocalS,
                                                   smokeGpu.tuning, bestMat, time,
                                                   seedS, densMulS,
                                                   sunLocalS, ubo.lightColor, densS, ssm.heat, ltSm);
                            // Depth shading: brightness falls gently with
                            // marched-in depth, so the lit face reads
                            // against the mass without hollowing the core.
                            float depthInS = max(ts - loS, 0.0);
                            emisS *= 0.55 + 0.45 * exp(-depthInS * 0.002);
                            // Peak-density sample owns the density views; the
                            // compression/ripple/heat fields latch their own
                            // peaks above (reference semantics).
                            if (densS > dbgPeakD) {
                                dbgPeakD = densS;
                                dbgSmokeDens = ssm.density;
                                dbgSmokeTunnel = ssm.tunnel;
                                dbgSmokeTurb = ssm.turb;
                                dbgSmokeWake = ssm.wake;
                                dbgSmokeFinal = ssm.finalD;
                                dbgSmokeLight = ltSm;
                            }
                            float extinctS = clamp(densS * (0.5 + bestMat.absorption) * 0.08, 0.0, 4.0);
                            float aStepS = clamp(1.0 - exp(-extinctS * dtS * 2.0), 0.0, 1.0);
                            if (tFirst < 0.0 && (1.0 - trans) + aStepS * trans > 0.03) tFirst = ts;
                            float wgtS = trans * aStepS;
                            accum += wgtS * emisS;
                            tDepthAccum += wgtS * ts;
                            trans *= (1.0 - aStepS);
                            if ((1.0 - trans) >= opacityThresh) break;
                        }
                        // Hot bore glow: heat emits even where the smoke ran
                        // thin, so the tunnel reads instead of vanishing.
                        // Additive only (never occludes); heat-strength slider
                        // matches the reference uHeatStrength (0 = off).
                        if (ssm.heat > 0.01 && smokeGpu.tuning.heatStrength > 0.0) {
                            vec3 heatWarm = mix(vec3(smokeGpu.tuning.smokeColor),
                                               vec3(1.0, 0.48, 0.15), 0.75);
                            accum += trans * heatWarm
                                   * (ssm.heat * smokeGpu.tuning.heatStrength) * dtS;
                        }
                        ts += dtS;
                    }
                    smokeResolved = true;
                    t = tA1 + 1e-4;
                    if ((1.0 - trans) >= opacityThresh) break;
                    continue;
                }
                // Analytic miss (grazing resolved by the SDF): sphere-trace
                // through without accumulating.
                dt = clamp(dBest * safety, minStep, maxStep);
            } else {
                // Approaching the ball: exact sphere tracing to its surface.
                dt = clamp(dBest * safety, minStep, maxStep);
            }
        } else
#endif
        if (isSmoke) {
            // Volume already resolved behind us (or a surface mode, handled
            // by the zero-crossing hit above): sphere-trace through without
            // accumulating so fire ahead still marches normally.
            dt = clamp(dBest * safety, minStep, maxStep);
        } else if (bestDef.prim == SDF_PRIM_TEXT_GLYPH) {
            // Text is an opaque surface only. In volume/emissive modes a
            // sample that has not reached the hit epsilon must keep
            // sphere-tracing instead of falling into the fire density path.
            dt = clamp(dBest * safety, minStep, maxStep);
        } else if (pitchSolid) {
            // Millimetre turf blades: allow sub-centimetre steps near the
            // field so the global 5 cm fire/smoke minStep cannot skip them.
            dt = clamp(dBest * safety, min(minStep, 0.0010), maxStep);
        } else {
        if (dBest < eps) {
            // Volume/emissive modes treat the interior as dense (no hard surface).
            dBest = eps;
        }

        // Fire step law: for deformed definitions (noise-deform bit0 or a
        // FLAME with spikes) the step is additionally capped at the deform
        // feature scale dtCap = dsBest (noise features are O(1) canonical
        // units, i.e. about one instance size). This keeps the deformed
        // bands sampled instead of skipping them with a maxStep-sized jump;
        // undeformed primitives keep the original plain maxStep clamp.
        bool deformStep = ((bestDef.deformFlags & 1u) != 0u) || (bestDef.prim == SDF_PRIM_FLAME);
        float dtCap = dsBest;
        dt = deformStep
             ? clamp(dBest * safety, minStep * wScale, min(maxStep, dtCap))
             : clamp(dBest * safety, minStep * wScale, maxStep);
        // Interior of a deformed field: sample evenly at half the deform
        // feature scale even when dBest was clamped to eps above (the raw
        // sample said we are inside), instead of taking minStep-sized jumps.
        if (deformStep && insideField) {
            dt = min(dt, dtCap * 0.5);
        }
        float soft = 0.15 * wScale;
        float body = 1.0 - smoothstep(-soft, soft, dBest);
        if (body > 0.001) {
            // Flame-local height fraction drives temperature and the top
            // fade: 0 at the flame base, 1 at its tip. (Container height is
            // useless here — one container spans many flames of all sizes,
            // which painted every flame a single flat temperature.)
            float hn = clamp((p.y - bMin.y) / containerH, 0.0, 1.0);
            if (bestDef.prim == SDF_PRIM_FLAME) {
                float bds;
                vec3 bq = sdfWorldToLocal(p, bestInst, bds);
                hn = clamp(bq.y / max(bestDef.params0.y, 1e-3), 0.0, 1.0);
            }
            float nse = sdfNoise(p * 0.7 + vec3(bestInst.seed * 19.0));
            float temp = clamp((1.0 - hn) * (0.35 + 0.65 * clamp(body, 0.0, 1.0)) + (nse - 0.5) * 0.35, 0.0, 1.0);
            temp *= max(bestMat.tempScale, 0.0) * max(bestInst.intensity, 0.0);
            vec4 ve = sdfEvaluateVolume(dBest, hn, nse, bestMat, temp);
            densV = ve.a;
            emisV = ve.rgb;
        } // end if (body > 0.001), fire path
        } // end else (non-smoke path)
        // Shared front-to-back accumulation for fire and smoke volumes.
        if (densV > 0.001) {
            // Smoke-only extinction scale 0.08: the material values are
            // tuned for dense little flames; a cloud hundreds of meters
            // across needs a per-meter coefficient an order of magnitude
            // smaller or one step goes opaque (which is what made the look
            // track the camera). ~e-fold per 90 m at typical density.
            // Flames keep their original coefficient.
            float extinctScale = isSmoke ? 0.08 : 1.0;
            float extinct = clamp(densV * (0.5 + bestMat.absorption) * extinctScale, 0.0, 4.0);
            float aStep = clamp(1.0 - exp(-extinct * dt * 2.0), 0.0, 1.0);
            if (tFirst < 0.0 && (1.0 - trans) + aStep * trans > 0.03) tFirst = t;
            float wgt = trans * aStep;
            accum += wgt * emisV;
            tDepthAccum += wgt * t; // weights telescope to alpha: centroid = sum/alpha
            trans *= (1.0 - aStep);
            if ((1.0 - trans) >= opacityThresh) break; // early termination
        }
        t += dt;
    }

    // Smoke debug views (§24): 0 = normal smoke (falls through), 1-10 below.
    // Stored in debugFlags bits 4-7 so the fire debug views (bits 0-2) are
    // unaffected. L14: compiled out of stripped (SDF_STRIP_DEBUG=1) variants.
#if !SDF_STRIP_DEBUG
    uint smokeDbg = (debugFlags >> 4u) & 15u;
    // Cloud-only: solids shade as opaque bodies and have no volume samples
    // to visualize (a latched view would otherwise paint their background).
    if (smokeGpu.tuning.shape <= 0.5 && smokeDbg >= 1u && smokeDbg <= 11u) {
        vec3 sd = vec3(0.0);
        if (smokeDbg == 1u) {
            // Base smoke SDF sign: blue = inside, white = boundary, red = outside.
            float b = max(containerH * 0.02, 1.0);
            if (abs(dbgSmokeSDF) < b) sd = vec3(1.0);
            else if (dbgSmokeSDF < 0.0) sd = mix(vec3(0.0, 0.0, 1.0), vec3(0.0, 0.0, 0.1), clamp(-dbgSmokeSDF / (b * 8.0), 0.0, 1.0));
            else sd = mix(vec3(1.0, 0.0, 0.0), vec3(0.1, 0.0, 0.0), clamp(dbgSmokeSDF / (b * 8.0), 0.0, 1.0));
        } else if (smokeDbg == 2u) {
            sd = vec3(clamp(dbgSmokeDens, 0.0, 1.0));
        } else if (smokeDbg == 3u) {
            float v = clamp(dbgSmokeBullet / 50.0, -1.0, 1.0);
            sd = (v < 0.0) ? vec3(-v, 0.0, 0.0) : vec3(0.0, v, v * 0.5);
        } else if (smokeDbg == 4u) {
            sd = vec3(clamp(dbgSmokeTunnel, 0.0, 1.0));
        } else if (smokeDbg == 5u) {
            // Air compression (reference field view): shell/stagnation/
            // rarefaction, same +1/2.5 mapping, peak along the ray. Rays
            // that miss the smoke get the reference's dark field backdrop.
            sd = (dbgSmokeSampled > 0.5) ? smokeDebugRamp((dbgSmokePress + 1.0) / 2.5)
                                         : vec3(0.015, 0.02, 0.04);
        } else if (smokeDbg == 6u) {
            // Compression ripple ("wave"): signed wall ripple mapped 0..1.
            sd = (dbgSmokeSampled > 0.5) ? smokeDebugRamp(0.5 + 0.5 * dbgSmokeWave)
                                         : vec3(0.015, 0.02, 0.04);
        } else if (smokeDbg == 7u) {
            // Signed velocity field magnitude (m/s): white = full
            // entrainment speed (wakeExpansion * bullet speed, ~77 m/s).
            sd = vec3(clamp(dbgSmokeTurb / 80.0, 0.0, 1.0));
        } else if (smokeDbg == 8u) {
            sd = vec3(clamp(dbgSmokeWake, 0.0, 1.0));
        } else if (smokeDbg == 9u) {
            sd = vec3(clamp(dbgSmokeFinal, 0.0, 1.0));
        } else if (smokeDbg == 11u) {
            // Heat (reference field view): wall band + lingering wake trail.
            sd = (dbgSmokeSampled > 0.5) ? smokeDebugRamp(dbgSmokeHeat)
                                         : vec3(0.015, 0.02, 0.04);
        } else {
            float h = maxSteps > 0 ? clamp(float(steps) / float(maxSteps), 0.0, 1.0) : 0.0;
            sd = mix(vec3(0.0, 0.1, 0.0), vec3(0.0, 1.0, 0.3), h);
        }
        outColor = vec4(sd, 1.0);
        gl_FragDepth = sdfProjDepth(ro, rd, (tFirst >= 0.0) ? tFirst : tEnter);
        return;
    }
#endif // !SDF_STRIP_DEBUG

#if !SDF_STRIP_DEBUG
    if (debugView) {
        // Bit 0 enables a debug view; bits 1-2 select which one:
        //   0 = march steps (traversal cost heat)
        //   1 = candidate hits (BLACK = ray never evaluated any flame SDF:
        //       grid empty along the ray or every bound test rejected)
        //   2 = field proximity (WHITE = ray passed within ~0 m of a flame
        //       surface; BLACK = closest approach > 3 m: SDF never got small)
        uint dbgMode = (debugFlags >> 1u) & 3u;
        if (dbgMode == 1u) {
            float h = clamp(float(hits) / 24.0, 0.0, 1.0);
            outColor = vec4(sdfTemperatureColor(h), 1.0);
        } else if (dbgMode == 2u) {
            float c = 1.0 - smoothstep(0.0, 3.0, minAbsD);
            outColor = vec4(sdfTemperatureColor(c), 1.0);
        } else {
            float heat = maxSteps > 0 ? clamp(float(steps) / float(maxSteps) * 1.2,
                                              0.0, 1.0) : 0.0;
            outColor = vec4(sdfTemperatureColor(heat), 1.0);
        }
        gl_FragDepth = sdfProjDepth(ro, rd, (tFirst >= 0.0) ? tFirst : tEnter);
        return;
    }
#endif // !SDF_STRIP_DEBUG

    if (hit) {
        outColor = vec4(hitColor, 1.0);
        gl_FragDepth = sdfProjDepth(ro, rd, hitT);
        return;
    }
    float alpha = 1.0 - trans;
    if (alpha < 0.01) discard;
    outColor = vec4(accum, alpha);
    // Fire depth = radiance centroid (transmittance-weighted mean distance),
    // NOT first contact: entry wisps would otherwise glue the whole flame to
    // the nearest depth and smear it over occluding terrain. The centroid
    // sits in the visible flame mass, so the composite depth test occludes
    // correctly and nearer flame pixels win over farther ones.
    float tDepth = (tFirst >= 0.0) ? tFirst : tEnter;
    if (alpha > 1e-4) tDepth = tDepthAccum / alpha;
    gl_FragDepth = sdfProjDepth(ro, rd, tDepth);
}
