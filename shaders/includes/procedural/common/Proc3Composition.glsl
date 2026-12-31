#ifndef PROC3_COMPOSITION_GLSL
#define PROC3_COMPOSITION_GLSL

#include "Proc3Types.glsl"
#include "Proc3Math.glsl"

// ── Shared composition / output ──────────────────────────────────────────

// Structural normalized relief built from the family fields. Kept available in
// geometry-only variants (where bump is compiled out) so scalar surface-shift
// materials and the raymarch CSG path agree on the same signed field.
float proc3ReliefOfFields(const ProceduralTextureParamsGpu p,
                          const Proc3Fields f) {
    float sdCombined = min(f.sdSolid, f.sdAccent * 0.72 + 0.015);
    float r = clamp(-sdCombined * 1.65, -1.0, 1.0);
    float bumpAmt = clamp(p.shapeD.w, 0.0, 2.0) *
                    clamp(p.shapeB.w, 0.0, 2.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    r = clamp(r + f.bump * (0.35 + 0.65 * f.bump) *
                    clamp(bumpAmt, 0.0, 1.5),
              -1.0, 1.0);
#else
    r = clamp(r + 0.0 * bumpAmt, -1.0, 1.0);
#endif
    return r;
}

#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
float proc3ReliefField(const ProceduralTextureParamsGpu p,
                       const Proc3Fields f) {
    return proc3ReliefOfFields(p, f);
}

vec4 proc3ComponentWeights(const ProceduralTextureParamsGpu p,
                           const Proc3Fields f) {
    vec4 pct = proc3NormalizedPct(p);
    float organic = clamp(p.componentB.x, 0.0, 1.0);
    // Secondary share is selected inside the solid area by a geometric
    // component mask (f.secondaryMix, e.g. pebbles/leaves/strata/chips) mixed
    // with a 3D cell/noise selector. The explicit percentage sets the
    // threshold; organicBlend widens the transition so biomes/grounds mix.
    float ratio = pct.y / max(pct.x + pct.y, 1.0e-4);
    float fieldSel = clamp(f.cellHash * 0.40 +
                               (0.5 + 0.5 * f.macro) * 0.18 +
                               (0.5 + 0.5 * f.gapEstimate) * 0.10 +
                               f.secondaryMix * 0.55,
                           0.0, 1.0);
    fieldSel = clamp(mix(fieldSel, f.secondaryMix, 0.72), 0.0, 1.0);
    float spread = mix(0.015, 0.28, organic);
    float sec = smoothstep(1.0 - ratio - spread,
                           1.0 - ratio + spread, fieldSel);
    float joint = smoothstep(0.0, 0.10, f.jointMask) *
                  smoothstep(0.0, 0.025, pct.z);
    float accent = clamp(f.accentMask, 0.0, 1.0);
    float rest = 1.0 - accent;
    float solid = (1.0 - joint) * rest;
    vec4 w = vec4(solid * (1.0 - sec), solid * sec, joint * rest, accent);
    float sum = w.x + w.y + w.z + w.w;
    if (!(sum > 1.0e-4)) return pct;
    return w / sum;
}
#endif // OCTREE_PROCEDURAL_GEOMETRY_ONLY (shading-only weight/relief helpers)

// Conservative Lipschitz bound (tile units) computed analytically by
// src/geometry/procedural/ProceduralSdfBounds and packed into the profile record. Keeping the
// derivation on the CPU avoids duplicating the branchy bound arithmetic in
// every ray-march shader while preserving the exact same contract.
float proc3LipschitzBound(const ProceduralTextureParamsGpu p) {
    return max(p.lipParams.x, 1.0e-4);
}

// True 3D material solid SDF in world metres, normalized to a conservative
// 1-Lipschitz field: F_world(p) = sd(q) * tileWorld / L_q, q = p * (1/tileWorld).
// |grad_world F| <= (L_q / tileWorld) * (1 / L_q) = 1, so |F_world| is a valid
// safe sphere-trace distance to the material zero set.
float proc3FamilySd(const ProceduralTextureParamsGpu p, vec3 q) {
    Proc3Fields f = proc3FamilyFields(p, q);
    return min(f.sdSolid, f.sdAccent);
}

float procMaterial3DSolidWorld(const ProceduralTextureParamsGpu p, vec3 q,
                               float tileWorld) {
    float sd = proc3FamilySd(p, q);
    float invL = p.lipParams.y > 0.0 ? p.lipParams.y
                                     : 1.0 / proc3LipschitzBound(p);
    return sd * max(tileWorld, 1.0e-6) * invL;
}

// Lipschitz bound (world metres, w.r.t. world position) of the normalized
// material solid field above. It is <= 1 by construction; exposed for
// validation/debug views.
float procMaterial3DSolidLipschitzWorld(const ProceduralTextureParamsGpu p,
                                        float tileWorld) {
    return 1.0;
}

// Scalar surface-shift displacement in world metres for SurfaceShift
// materials (componentB.z == 2): h(p) = clamp(-sd(q)*1.65,-1,1) * reliefM.
// The clamp is 1-Lipschitz, so |grad_world h| <= 1.65 * reliefM * L_q /
// tileWorld. Uses the same combined family field as the CSG path and is
// available in geometry-only trace variants.
float procMaterial3DShiftWorld(const ProceduralTextureParamsGpu p, vec3 q,
                               float tileWorld, float reliefM) {
    float sd = proc3FamilySd(p, q);
    float r = clamp(-sd * 1.65, -1.0, 1.0);
    return r * reliefM;
}

// World-space Lipschitz bound of procMaterial3DShiftWorld.
float procMaterial3DShiftLipschitzWorld(const ProceduralTextureParamsGpu p,
                                        float tileWorld,
                                        float reliefM) {
    float Lq = proc3LipschitzBound(p);
    return 1.65 * abs(reliefM) * Lq / max(tileWorld, 1.0e-6);
}

// Always-available normalized scalar relief helper used by scalar fallback /
// trace normal reconstruction for surface-shift materials.
float procMaterial3DShiftField(const ProceduralTextureParamsGpu p, const vec3 q) {
    Proc3Fields f = proc3FamilyFields(p, q);
    return proc3ReliefOfFields(p, f);
}

#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
// Signed relief field in [-1,1] (slice/preview and legacy scalar helpers).
// Positive values move outward, negative values recess. The ray-marched solid
// path uses procMaterial3DSolidWorld() with real CSG (or the scalar surface
// shift for SurfaceShift materials) instead of this scalar helper.
float procMaterial3DField(const ProceduralTextureParamsGpu p, const vec3 q) {
    Proc3Fields f = proc3FamilyFields(p, q);
    return proc3ReliefField(p, f);
}

float procMaterial3DHeight(const ProceduralTextureParamsGpu p, const vec3 q) {
    return clamp(0.5 + 0.5 * procMaterial3DField(p, q), 0.0, 1.0);
}

// Full world-space material evaluation: volume components selected by the
// profile percentages produce albedo/roughness/AO/water plus the signed relief.
// The family/geometry composition is evaluated exactly once here and reused
// for component weights, relief and every colour/roughness term.
Proc3Sample proc3EvaluateFieldsLodAt(const ProceduralTextureParamsGpu p,
                                     const Proc3Fields f, const vec3 q,
                                     float qPixel, vec3 worldPos,
                                     vec3 worldNormal, uvec4 surfaceRuntime,
                                     bool sceneContext) {
    vec4 w = proc3ComponentWeights(p, f);
    float relief = proc3ReliefField(p, f);

    float seed = float(p.header.w % 100000u);
    const int qOct = clamp(int(p.qualityParams.z + 0.5), 1, 5);
    const float qDetail = clamp(p.qualityParams.x, 0.25, 2.0);
    const float qShade = clamp(p.qualityParams.y, 0.0, 1.5);
    const float baseFreq = max(2.0, floor(p.shapeB.x * qDetail + 0.5));
    const float octaveBudget = procNoiseOctaveBudget(baseFreq, qPixel);
    float detail = proc3FbmLod(q, baseFreq, qOct, seed + 7.0, qPixel);
    // One periodic analytic wave supplies the grain channel instead of a
    // second independent 2-octave 3D fBm. Its single octave follows the same
    // Nyquist fade as the fBm octaves.
    const float grainFreq =
        max(2.0, floor(p.shapeC.x * 0.35 * qDetail + 0.5));
    const float grainFade = clamp(procNoiseOctaveBudget(grainFreq, qPixel),
                                  0.0, 1.0);
    float grain = proc3Wave1(q, grainFreq, seed + 11.0) * grainFade;
    const float detailFade = clamp(octaveBudget / float(qOct), 0.0, 1.0);

    float jitter = (f.cellHash - 0.5) *
                   clamp(p.extraA.w, 0.0, 2.0) * 0.40;
    vec3 c0 = p.colorA.rgb * (1.0 + jitter * 0.42 + f.macro * 0.10);
    vec3 c1 = p.colorB.rgb * (1.0 - jitter * 0.28 + detail * 0.09);
    vec3 c2 = p.colorC.rgb * (0.88 + 0.22 * (0.5 + 0.5 * detail));
    vec3 c3 = p.colorD.rgb * (0.88 + 0.24 * (0.5 + 0.5 * f.macro));

    float colorVar = clamp(p.colorA.w, 0.0, 1.0);
    c0 = mix(c0, c1, clamp(max(f.macro, 0.0) * colorVar * 0.22, 0.0, 0.22));
    // Strata / band tint: rock layers, wood latewood, sand ripples, flesh veins.
    c0 = mix(c0, c1, clamp(f.strata * colorVar * 0.35, 0.0, 0.35));
    // Secondary component colour follows its geometric mask.
    c1 = mix(c1, c0, clamp((1.0 - f.secondaryMix) * 0.18, 0.0, 0.18));

    // Joint tint bleeds onto the solid faces near crevices; edgeWear lightens
    // exposed rims. Both are driven by the same 3D SDF distance.
    float edgeNear = clamp(1.0 - abs(f.sdSolid) * 3.5, 0.0, 1.0) *
                     (1.0 - f.gapEstimate);
    float jointTint = clamp(p.colorC.w, 0.0, 1.0);
    c0 = mix(c0, c2, edgeNear * jointTint * 0.35);
    c1 = mix(c1, c2, edgeNear * jointTint * 0.25);
    // Accent amount modulates accent colour strength against primary colour.
    c3 = mix(c0, c3, clamp(0.55 + 0.45 * p.colorD.w, 0.0, 1.0));

    vec3 albedo = c0 * w.x + c1 * w.y + c2 * w.z + c3 * w.w;
    // Geometric pattern motifs (azulejo/patchwork/checker/plaid) paint the
    // secondary/joint/accent colour across the actual pattern volume.
    float motif = clamp(f.motif, 0.0, 1.0);
    if (motif > 0.0) {
        vec3 motifColor = mix(c1, c3, clamp(0.25 * p.colorD.w, 0.0, 0.4));
        albedo = mix(albedo, motifColor, motif * 0.90);
    }
    albedo *= 1.0 + clamp(p.shapeD.z, 0.0, 1.0) * edgeNear * 0.12;
    // Material-file appearance details: contrast/saturation, roughness, AO
    // and gloss/emissive modulation.
    albedo = clamp(mix(vec3(dot(albedo, vec3(0.2126, 0.7152, 0.0722))),
                       albedo, clamp(1.0 + f.materialStyle.w, 0.0, 1.8)) *
                   (1.0 + f.materialStyle.w * 0.15), 0.0, 1.0);

    float micro = clamp(p.surfaceB.y, 0.0, 1.0) *
                  clamp(0.35 + 0.65 * qShade, 0.0, 1.5) *
                  mix(0.35, 1.0, detailFade);
    albedo *= 1.0 + detail * (0.10 + 0.12 * micro) +
              grain * (0.05 + 0.10 * micro);
    float pore = max(grain, 0.0);
    albedo *= 1.0 - pore * clamp(p.shapeC.y, 0.0, 1.0) * 0.18;

    float rough0 = clamp(p.surfaceA.x + (f.cellHash - 0.5) * 0.08 +
                         detail * 0.05, 0.02, 1.0);
    float rough1 = clamp(p.surfaceA.x + (f.cellHash - 0.5) * 0.10 -
                         0.04 + f.macro * 0.06, 0.02, 1.0);
    float rough2 = clamp(p.surfaceA.x + 0.14 +
                         (0.5 + 0.5 * detail) * 0.08, 0.02, 1.0);
    float rough3 = mix(p.surfaceA.x, 0.92, 0.55);
    float rough = rough0 * w.x + rough1 * w.y + rough2 * w.z + rough3 * w.w;
    rough += (f.macro * 0.05 + detail * 0.04 + grain * 0.03) *
             clamp(p.surfaceB.z, 0.0, 1.0);
    rough -= p.surfaceA.y * 0.20 + p.surfaceB.w * 0.25 +
             p.surfaceA.z * 0.22;
    rough = mix(rough, min(rough, 0.22),
                clamp(p.surfaceA.w * 0.55, 0.0, 0.8));
    rough += f.materialStyle.x * 0.25;
    rough = clamp(rough, 0.02, 1.0);

    float aoStrength = clamp(p.surfaceB.x, 0.0, 1.0);
    float cavity = w.z * (0.55 + 0.35 * clamp(p.shapeA.w, 0.0, 1.5)) +
                   pore * clamp(p.shapeC.y, 0.0, 1.0) * 0.25;
    float ao = clamp(1.0 - aoStrength * cavity *
                     clamp(1.0 + f.materialStyle.y, 0.2, 2.0), 0.15, 1.0);

    // Water: puddle surfaces become dark, smooth, reflective and unoccluded;
    // wet films darken and gloss the underlying material.
    float water = clamp(max(f.waterMask, f.wetMask * 0.55), 0.0, 1.0) *
                  smoothstep(0.04, 0.30, clamp(p.surfaceA.w, 0.0, 1.0));
    float wet = clamp(f.wetMask * smoothstep(0.02, 0.25,
                                             clamp(p.surfaceA.w, 0.0, 1.0)),
                      0.0, 1.0);
    albedo *= 1.0 - clamp(p.surfaceA.w, 0.0, 1.0) * 0.26;
    // Standing water tints the surface toward a deep water colour; wet films
    // only darken/saturate the substrate.
    vec3 waterTint = vec3(0.025, 0.045, 0.050);
    albedo = mix(albedo, mix(albedo * 0.55, waterTint, 0.45), f.waterMask);
    albedo *= 1.0 - wet * 0.14;
    rough = mix(rough, 0.035, clamp(water, 0.0, 1.0));
    ao = mix(ao, 1.0, clamp(f.waterMask * 0.85 + wet * 0.15, 0.0, 1.0));
    albedo = mix(albedo, p.colorB.rgb, clamp(p.surfaceB.w * 0.10, 0.0, 0.15));
    albedo = clamp(albedo, 0.0, 1.0);

    Proc3Sample s;
    s.relief = relief;
    s.height = clamp(0.5 + 0.5 * relief, 0.0, 1.0);
    s.albedo = albedo;
    s.roughness = rough;
    s.metallic = clamp(p.surfaceA.z, 0.0, 1.0) *
                 (1.0 - clamp(water * 0.65 + wet * 0.20, 0.0, 0.9));
    s.ao = ao;
    s.primaryWeight = w.x;
    s.secondaryWeight = w.y;
    s.jointWeight = w.z;
    s.accentWeight = w.w;
    s.water = clamp(water, 0.0, 1.0);
    s.wet = wet;
    s.emissive = p.colorD.rgb *
                 max(f.materialStyle.z, 0.0) * 0.65;
    if (sceneContext) {
        return proc3ApplyProfileAppearanceScene(p, s, q, qPixel, worldPos,
                                                worldNormal, surfaceRuntime);
    }
    return proc3ApplyProfileAppearance(p, s, q, qPixel);
}

Proc3Sample proc3EvaluateFieldsLod(const ProceduralTextureParamsGpu p,
                                   const Proc3Fields f, const vec3 q,
                                   float qPixel) {
    return proc3EvaluateFieldsLodAt(p, f, q, qPixel, vec3(0.0),
                                    vec3(0.0, 1.0, 0.0), uvec4(0u), false);
}

Proc3Sample proc3EvaluateFieldsLodScene(const ProceduralTextureParamsGpu p,
                                        const Proc3Fields f, const vec3 q,
                                        float qPixel, vec3 worldPos,
                                        vec3 worldNormal,
                                        uvec4 surfaceRuntime) {
    return proc3EvaluateFieldsLodAt(p, f, q, qPixel, worldPos, worldNormal,
                                    surfaceRuntime, true);
}

Proc3Sample procEvaluateMaterial3DLod(const ProceduralTextureParamsGpu p,
                                      const vec3 q, float qPixel) {
    return proc3EvaluateFieldsLod(p, proc3FamilyFields(p, q), q, qPixel);
}

Proc3Sample procEvaluateMaterial3DLodScene(const ProceduralTextureParamsGpu p,
                                           const vec3 q, float qPixel,
                                           vec3 worldPos, vec3 worldNormal,
                                           uvec4 surfaceRuntime) {
    return proc3EvaluateFieldsLodScene(p, proc3FamilyFields(p, q), q, qPixel,
                                       worldPos, worldNormal, surfaceRuntime);
}

Proc3Sample procEvaluateMaterial3D(const ProceduralTextureParamsGpu p,
                                   const vec3 q) {
    return procEvaluateMaterial3DLod(p, q, 0.0);
}
#endif // OCTREE_PROCEDURAL_GEOMETRY_ONLY (shading-only evaluator)

#endif // PROC3_COMPOSITION_GLSL
