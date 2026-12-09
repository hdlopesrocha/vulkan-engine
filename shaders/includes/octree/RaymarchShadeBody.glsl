// ── Octree SDF raymarch: shading body (pass 2 of the split) ───────────────
//
// Declares the final colour output and the raster-parity solid shading body,
// then resolves the marched hit exactly as the original single-pass shader
// did: water interface normal blend, solid material/ring reconstruction, the
// displacement diagnostics, the LOD-locked sun-shadow march (through
// shadeSolidSurface) and the water composition. rmShadeResolvedHit is the
// whole "after the hit" half of the old main(), verbatim, so the split
// shading pass and the single-pass fallback cannot drift.

#ifndef OCTREE_RAYMARCH_SHADE_BODY_GLSL
#define OCTREE_RAYMARCH_SHADE_BODY_GLSL

layout(location = FRAG_OUT_COLOR) out vec4 outColor;

// Solid surface shading (extracted): writes outColor; debug branches return.
#include "../solid/SolidSurface.glsl"

// ── Water secondary-lobe distance budget (T2) ──────────────────────────────
// The water surface owns the lower half of both reference water frames, from
// the near shore to the horizon, so the accepted primary hit distance
// (nearestT, world metres) spans a few hundred metres to several kilometres
// across that half-screen. Both secondary water lobes are SDF marches whose
// cost is per pixel and independent of what they find, so the hit distance is
// the bound that makes the shading pass follow the visible water work.
//
// The values come from the reference cameras: Lisbon sits 450 m above the
// Tagus (visible water from ~600 m to the far shore at ~4 km), Madeira 2.2 km
// above the ocean (every default-frame water pixel is >= 3 km away). A
// horizontal water plane sends the mirror ray off at the camera's depression
// angle, so a 450 m eye at 900 m already mirrors ~27 deg above the horizon
// (~68 deg from the Madeira eye): past RM_WATER_REFLECTION_MAX_DIST the
// reflection lobe was marching empty sky and landing on its own procedural-sky
// fallback anyway. The water there is open river/ocean too, so the surface sun
// shadow past RM_WATER_SHADOW_MAX_DIST is unshadowed except where a distant
// ridge would have silhouetted it.
//
// Contract:
//   * inside a cap the exact pre-T2 path runs, so the near water is identical;
//   * reflection past its cap takes the R4 skip path (procedural sky + clouds)
//     instead of a march, so far water keeps a sky reflection (no black/NaN);
//   * surface shadow past its cap keeps the unshadowed value (0.0 in this
//     convention: solidShadowTrace returns 1.0 when the light is blocked) and
//     the last band up to the cap fades the occlusion out, so the cap cannot
//     draw a shadow edge across the far water;
//   * the refracted bed keeps its own shading, unbounded: it is the surface
//     under the water, not a secondary lobe.
//
// The water A/B measured reflections at -56.46 ms and surface shadows at
// -38.58 ms of Lisbon's 123.18 ms shading pass; these caps remove the far-water
// share of both (in the Lisbon and Madeira default frames most water rows sit
// beyond the caps, and past ~1 km a horizontal water plane at these eye heights
// mirrors empty sky), while every pixel that carries a visible near-water
// reflection stays inside the cap. If a close-to-water camera still shows the
// reflection cut, fade the reflection lobe into the same sky fallback over a
// band ending at the cap instead of raising it: the march cost only returns
// inside the band.
// RM_WATER_SHADOW_FADE_START must stay below RM_WATER_SHADOW_MAX_DIST.
const float RM_WATER_REFLECTION_MAX_DIST = 900.0;  // metres, camera to water hit
const float RM_WATER_SHADOW_FADE_START = 1000.0;   // metres, fade starts here
const float RM_WATER_SHADOW_MAX_DIST = 1400.0;     // metres, no shadow past this
// Opt-in switch (OctreeRaymarchRenderer::kFlagsWaterDistanceCaps, set from
// VULKAN_WATER_DISTANCE_CAPS=1). The caps are OFF by default: the reference
// A/B shows they flatten the water surface because the reflection lobe also
// carries the sky/cloud detail at these camera heights. The renderer clears
// this bit unless the environment opts in, so the default frame is the
// pre-T2 image while the measured cost is one run away.
const uint RM_WATER_DISTANCE_CAPS_FLAG = 4u;

// ── Reflection march step LOD (T2, default path) ───────────────────────────
// The distance caps above are all-or-nothing (past the cap the lobe is not
// marched at all), which is what flattens the Tagus. This LOD is the
// quality-preserving alternative and is always active: it never removes the
// reflection lobe, it only bounds how many iterations the mirror march may
// spend once the water pixel is far from the camera.
//
// `nearestT` is the accepted camera-ray distance to this water hit, in metres,
// so the rule follows the visible water: a near/mid pixel keeps the full
// RM_SECONDARY_STEPS budget and its march is bit-for-bit the pre-T2 one, while
// a far pixel ramps down to RM_WATER_REFLECTION_LOD_MIN_STEPS (half). Half is
// the T2 expected-gain rate (the report's "half reflection" band), and the
// budget is an iteration ceiling rather than a step-size change, so a mirror
// ray that lands inside the budget produces the identical hit and colour.
// Only a ray that would have needed more iterations than the reduced budget
// falls back to the miss path's procedural sky - which is what far water
// reflects anyway at these eye heights: a horizontal water plane ~450 m below
// the Lisbon eye mirrors ~27 deg above the horizon (Madeira, at 2.2 km, is far
// steeper), i.e. empty sky rather than a silhouette.
//
// Refraction and the surface shadow are deliberately NOT derived from this
// value: the lobe loop passes the budget per lobe, the refracted bed keeps
// RM_SECONDARY_STEPS (it is the visible surface under the water) and the SDF
// sun shadow keeps its own LOD-locked budget in solidShadowTrace().
// Visual gate for the orchestrator: Lisbon and Madeira water screenshots at the
// default and a close camera; the close reflection must be unchanged.
const float RM_WATER_REFLECTION_LOD_FULL_DIST = 400.0;  // m, full budget
const float RM_WATER_REFLECTION_LOD_FAR_DIST = 2000.0;  // m, floor reached
const int RM_WATER_REFLECTION_LOD_MIN_STEPS = 256;      // floor (= half)
// RM_WATER_REFLECTION_LOD_FULL_DIST must stay below
// RM_WATER_REFLECTION_LOD_FAR_DIST.

// Step budget for the reflection lobe at one water pixel. A NaN or negative
// distance is not a proof of distance, so it keeps the full march.
int rmWaterReflectionBudget(float cameraToHit) {
    if (!(cameraToHit > RM_WATER_REFLECTION_LOD_FULL_DIST))
        return RM_SECONDARY_STEPS;
    if (cameraToHit >= RM_WATER_REFLECTION_LOD_FAR_DIST)
        return RM_WATER_REFLECTION_LOD_MIN_STEPS;
    const float k = (cameraToHit - RM_WATER_REFLECTION_LOD_FULL_DIST) /
                    (RM_WATER_REFLECTION_LOD_FAR_DIST -
                     RM_WATER_REFLECTION_LOD_FULL_DIST);
    // ceil(): a pixel just past the near band keeps the full budget, so the LOD
    // never shaves a single step exactly at the boundary.
    return clamp(int(ceil(mix(float(RM_SECONDARY_STEPS),
                              float(RM_WATER_REFLECTION_LOD_MIN_STEPS),
                              clamp(k, 0.0, 1.0)))),
                 RM_WATER_REFLECTION_LOD_MIN_STEPS, RM_SECONDARY_STEPS);
}

// Shade one raymarched solid hit: reconstruct the material payload, fill the
// shared fragment globals and run the raster solid shading body. Returns the
// shaded color (outColor is the target shadeSolidSurface writes).
vec3 rmShadeSolidHit(uint root, uint node, int brush, vec3 pos, vec3 rd,
                     vec3 acceptedNormal) {
    // The effective LOD of this surface hit is the cell that produced it. Any
    // shadow ray started by this shading pass inherits that exact cell size.
    rmInheritedLodSize = rmNodeSize(node);
    RmHitShading h = rmResolveHitShading(rmRoots[root].node, node,
                                         max(brush, 0), pos, rd, acceptedNormal);
    rmWriteFragGlobals(pos, h);
    // Secondary water lobes deliberately do not add diffuse GI: only the
    // camera-visible primary hit spawns bounce rays, so the cost stays
    // samples-per-pixel instead of samples-per-secondary-hit.
    shadeSolidSurface(vec3(0.0));
    return outColor.rgb;
}

// Water shading for a raymarched water-layer hit.
//
// The octree raymarch draws water inside the SOLID pass (opaque color+depth),
// so the raster water renderer's own targets, its separate underwater pass and
// the previous-frame screen-space sources do not exist for this surface.
// Both lobes are therefore traced through the SAME SDF octree the primary ray
// used (no SSR / no previous-frame color dependency):
//   * refraction: the Snell-bent ray continues through the water to the SOLID
//     lake bed, which is shaded with the raster path's shadeSolidSurface() and
//     attenuated by the water column (absorption + tint);
//   * reflection: a ray from the wave-displaced surface along the mirror
//     direction marches the solid roots and shades the hit, with procedural
//     sky + clouds as the miss value;
//   * the swell (wind-driven Gerstner slope) and the per-pixel FBM ripple
//     detail (shared with the raster surface) perturb the normal and move the
//     ray origins, so both images animate with the live wind;
//   * the two are composed with the raster surface's exact Fresnel/strength
//     mirror mix, and the SDF surface shadow darkens the result.
//
// Distance contract (T2): nearestT is the camera distance of the accepted
// primary water hit. The reflection march and the surface SDF shadow are
// bounded by it (RM_WATER_* above); inside the caps this function runs the
// unchanged pre-T2 path, past them the reflection lobe uses its miss-path sky
// fallback and the shadow uses the unshadowed value. The refracted bed is not
// distance bounded: it is the surface under the water, not a secondary lobe.
// Independently of the opt-in caps, the reflection march always takes the
// distance-scaled step budget from rmWaterReflectionBudget() (full near, half
// far), so the default path already scales its work with the visible water.
vec3 shadeRaymarchWaterSDF(WaterParamsNamed wp, vec3 hitPos, vec3 shadePos,
                           vec3 N, vec3 Nw, vec3 V, float nearestT) {
    vec3 toSun = normalize(-ubo.lightDirection);
    vec3 rd = -V;
    float ndv = clamp(dot(Nw, V), 0.0, 1.0);
    // Raster water Fresnel: Schlick base + refraction/reflection mix.
    float fresnel = clamp(0.02 + 0.98 * pow(1.0 - ndv,
                          clamp(wp.fresnelPower, 1.0, 8.0)), 0.0, 1.0);

    // Mirror weight of the reflection lobe, composed exactly like the raster
    // water surface (Reflection Strength is the mirror amount: 1 = full
    // mirror, 0 = physical Fresnel only; uniformReflection drops the Fresnel
    // factor). Evaluated BEFORE the lobes so the reflection lobe can be gated
    // on the weight it would actually be composed with (R4).
    float reflMix = wp.uniformReflection
        ? clamp(wp.reflectionStrength, 0.0, 1.0)
        : mix(fresnel, 1.0, clamp(wp.reflectionStrength, 0.0, 1.0));

    // Global settings gates: when off, the matching lobe is not ray marched at
    // all (the point of the toggle is to remove the secondary cost), not just
    // mixed out. The per-layer WaterSettings toggles still apply on top.
    const bool reflectionAllowed =
        wp.enableReflection && ubo.reflectionsEnabled != 0u;
    const bool refractionAllowed =
        wp.enableRefraction && ubo.refractionsEnabled != 0u;

    // R4: the reflection lobe is mixed into the pixel with reflMix, so a lobe
    // below the layer's skip weight can only move the result by
    // reflMix * |marched reflection - sky fallback|. Skip its full secondary
    // march (solid traversal + shading + the shading's shadow ray) and use the
    // procedural sky gradient the miss path already falls back to. A zero
    // weight disables the gate (reflMix >= 0 always holds).
    // T2: the same skip now also covers distance. Past
    // RM_WATER_REFLECTION_MAX_DIST the mirror ray leaves the water plane above
    // every silhouette the scene has (see the constants at the top of this
    // file), so the march was finding sky with extra steps: take the identical
    // fallback instead. Inside the cap the gate is the pre-T2 one, so the near
    // water keeps its marched reflection bit for bit.
    const bool waterDistanceCaps =
        (pc.flags & RM_WATER_DISTANCE_CAPS_FLAG) != 0u;
    const bool traceReflection =
        reflectionAllowed && reflMix >= max(wp.reflectionSkipWeight, 0.0) &&
        (!waterDistanceCaps || nearestT <= RM_WATER_REFLECTION_MAX_DIST);

    // SDF sun shadow on the water surface (the refracted bed carries its own).
    // The ray inherits the water hit's effective LOD; no CSM/map is sampled.
    // T2: only water inside RM_WATER_SHADOW_MAX_DIST traces it. Past the cap
    // surfaceShadow keeps 0.0, which is this convention's UNshadowed value
    // (solidShadowTrace returns 1.0 when the light is blocked) and leaves the
    // composition factor mix(1.0, 0.55, 0.0) == 1.0. The last band before the
    // cap fades the occlusion out so the cap cannot draw an edge across the
    // far water; below the band start the multiplier is exactly 1.0.
    float surfaceShadow = 0.0;
    if (ubo.shadowsEnabled != 0u &&
        (!waterDistanceCaps || nearestT <= RM_WATER_SHADOW_MAX_DIST)) {
        int shadowHint;
        surfaceShadow = solidShadowTrace(hitPos, Nw, toSun, shadowHint);
        if (waterDistanceCaps) {
            surfaceShadow *= 1.0 - smoothstep(RM_WATER_SHADOW_FADE_START,
                                              RM_WATER_SHADOW_MAX_DIST,
                                              nearestT);
        }
    }

    // ── Secondary lobes: refraction (bed) and reflection ──
    // Both lobes march the SOLID roots and shade the hit with the shared solid
    // shading body. They run through ONE loop so this function keeps a single
    // rmMarchSolidRoots / rmShadeSolidHit call site: every extra site is a full
    // clone of the secondary march + shading graph once the driver inlines,
    // and those clones dominated the cold pipeline compile. The loop bound
    // (lobeCount) is read from the water params (runtime value), so the driver
    // keeps the loop instead of unrolling it back into two copies; the
    // per-iteration gates (R4 weight, T2 distance) only guard the march.
    vec3 snellDir = refract(rd, Nw, 1.0 / max(wp.waterIor, 1.0));
    if (dot(snellDir, snellDir) < 1e-6) snellDir = reflect(rd, Nw); // total internal
    snellDir = normalize(snellDir);
    // Refraction Strength = amount of bending (0 = straight through).
    vec3 refrDir = normalize(mix(rd, snellDir,
                                 clamp(wp.refractionStrength, 0.0, 1.0)));
    if (!refractionAllowed) refrDir = rd;

    float thickness = max(wp.maxThickness, 0.0);
    // The refracted ray starts just below the flat SDF surface: the swell is a
    // shading/rotational deformation here, not a geometric displacement of the
    // marched plane, so the origin must stay on the real interface.
    vec3 refrOrigin = hitPos - N * 0.02; // just inside the water volume

    vec3 reflDir = normalize(reflect(rd, Nw));
    // Water is a height field: a microfacet never mirrors below the horizon,
    // and a downward secondary ray would re-hit the lake bed.
    reflDir = (length(reflDir.xz) > 1e-6 || reflDir.y > 1e-6)
        ? normalize(vec3(reflDir.x, max(reflDir.y, 0.0), reflDir.z))
        : Nw;
    vec3 reflOrigin = shadePos + Nw * 0.05;

    // The refraction lobe is lobe 0 and reflection is lobe 1 below, so the
    // count must keep the reflection slot when refraction is disabled.
    // Baseline: if every lobe is disabled, the water keeps its authored tint.
    vec3 refrCol = wp.waterColor;
    vec3 reflCol = vec3(0.0);
    const int lobeCount = reflectionAllowed ? 2 : (refractionAllowed ? 1 : 0);
    for (int lobe = 0; lobe < lobeCount; ++lobe) {
        const bool isReflection = (lobe != 0);
        vec3 lobeOrigin = isReflection ? reflOrigin : refrOrigin;
        vec3 lobeDir = isReflection ? reflDir : refrDir;
        uint hitRoot;
        uint hitNode;
        float hitT;
        int hitBrush;
        vec3 hitNormal;
        vec3 lobeCol;
        // R4/T2: a reflection lobe below the skip weight or past the distance
        // cap does not run its secondary march nor the shading/shadow of a
        // mirror hit; it takes the procedural sky fallback of the miss path
        // below. Guarding the call (instead of the whole iteration) keeps the
        // single rmMarchSolidRoots/rmShadeSolidHit call site this loop exists
        // for, so the T2 gate adds no clone of the march graph.
        //
        // T2 reflection step LOD: the budget is per lobe at that same single
        // call site. Refraction keeps RM_SECONDARY_STEPS (the bed is a primary
        // visible surface); the reflection lobe scales it with the camera-to-
        // water-hit distance, full near and half at/beyond the far band. The
        // surface shadow above is untouched: it runs its own LOD-locked budget.
        const int lobeBudget = isReflection
            ? rmWaterReflectionBudget(nearestT) : RM_SECONDARY_STEPS;
        bool lobeHit = false;
        if (isReflection ? traceReflection : refractionAllowed) {
            lobeHit = rmMarchSolidRoots(lobeOrigin, lobeDir, lobeBudget,
                                        hitRoot, hitNode,
                                        hitT, hitBrush, hitNormal);
        }
        if (lobeHit) {
            vec3 lobePos = lobeOrigin + lobeDir * hitT;
            // Shade the hit with the shared solid shading body (materials,
            // triplanar mapping, displacement parity, SDF shadows). It writes
            // outColor; the water composition below replaces it.
            vec3 hitColor = rmShadeSolidHit(hitRoot, hitNode, hitBrush, lobePos,
                                            lobeDir, hitNormal);
            if (!isReflection) {
                thickness = min(hitT, max(wp.maxThickness, 0.0));
                // Beer-Lambert absorption over the water column, then the same
                // tint ramp the raster surface uses (shore fade + transparency
                // cap).
                vec3 transmittance = exp(-min(
                    wp.absorption * max(thickness * wp.absorptionScale, 0.0),
                    vec3(2.5)));
                float depthFade = 1.0 - exp(-thickness * max(wp.depthFalloff, 1e-4));
                if (wp.tintShoreFadeDepth > 0.0 && thickness > 1e-4) {
                    depthFade *= smoothstep(0.0, max(wp.tintShoreFadeDepth, 1e-4), thickness);
                }
                float tintBlend = clamp(depthFade * wp.waterTint, 0.0,
                                        clamp(1.0 - wp.transparency, 0.0, 1.0));
                lobeCol = mix(hitColor * transmittance, wp.waterColor, tintBlend);
            } else {
                lobeCol = hitColor;
            }
        } else if (!isReflection) {
            // No bed within the layer: deep water, sky along the refracted ray
            // saturated to the deep tint (raster deep-water continuity).
            vec3 deep = proceduralSkyGradient(lobeDir, sky.horizonColor,
                                              sky.zenithColor, sky.exponent);
            lobeCol = mix(deep, wp.waterColor, 0.85);
        } else {
            lobeCol = proceduralSkyGradient(lobeDir, sky.horizonColor,
                                            sky.zenithColor, sky.exponent);
            if (sky.cloudsEnabled != 0u) {
                float day = smoothstep(-0.2, 0.2, -ubo.lightElevation);
                lobeCol += cloudApproxForReflection(lobeDir, toSun, day);
            }
        }
        if (isReflection) reflCol = lobeCol; else refrCol = lobeCol;
    }

    // ── Compose exactly like the raster water surface ──
    // reflMix (computed above, identical expression) is the mirror amount
    // matching WaterSurface.glsl. A gated lobe (R4 skip weight or the T2
    // distance cap) contributes the procedural sky fallback it just took
    // instead of a marched hit.
    vec3 color = refrCol;
    if (reflectionAllowed) color = mix(refrCol, reflCol, reflMix);
    return color * mix(1.0, 0.55, surfaceShadow);
}

// Shade one accepted primary hit. ro/rd reconstruct the camera ray; hitPos,
// t, node, root, brush and the accepted geometric normal come from the
// traversal (pass 1) either as function arguments (single-pass) or from the
// hit record texture (split pass). nearestT is consumed by the debug views and
// by the water shading body's distance contract (T2, RM_WATER_* above); the
// solid body itself needs no ray distance.
void rmShadeResolvedHit(vec3 ro, vec3 rd, vec3 hitPos, float nearestT,
                        uint nearestNode, uint nearestRoot, int nearestBrush,
                        vec3 nearestNormal) {
    rmCount(RM_COUNTER_HITS);
    // Effective primary LOD at the accepted hit. Preserved verbatim so every
    // shadow ray launched while shading this surface evaluates the same octree
    // representation (rmShadowMarchRoot). rmTraversePrimary also sets it for
    // the single-pass path; the split shading pass has no traversal state, so
    // it is recomputed here from the record's node index.
    rmInheritedLodSize = rmNodeSize(nearestNode);
    const bool isWater = rmRoots[nearestRoot].kind == 1u;
    // rmHitAllowed() already rejected solid DISCARD_BRUSH_INDEX cells and
    // non-upward water faces. Keep the solid guard as a defensive backstop;
    // water shading is driven by the +Y surface geometry, not the material
    // index (shore cells may still carry the NormalBrush discard value).
    if (!isWater && nearestBrush == RAYMARCH_DISCARD_BRUSH) discard;

    // Water hits use the analytic SDF normal directly: a water node is not a
    // terrain material cell, so the displacement and brush-blend machinery
    // (which follows a terrain height map) must not perturb its interface
    // normal. Keeping the water normal clean is what makes the
    // reflection/refraction directions stable pixel-to-pixel.
    vec3 normal;
    RmHitShading solidHit;
    if (isWater) {
        // Reuse the normal rmHitAllowed already solved at this exact hit.
        vec3 sdfNormal = (dot(nearestNormal, nearestNormal) > 1e-12)
            ? normalize(nearestNormal)
            : normalize(rmNodeNormal(nearestNode, hitPos));
        if (dot(sdfNormal, rd) > 0.0) sdfNormal = -sdfNormal;

        // The analytic gradient above is the TRILINEAR cell gradient, so it
        // jumps at every cell boundary and flat-shades curved water bodies
        // (the transparent spheres) into large facets. The raster water mesh
        // does not show those facets because it interpolates the per-vertex
        // cell normals across each Surface-Nets triangle. Reconstruct the same
        // local fan and barycentrically blend its corner normals. Flat water
        // (|n.y| ~ 1) keeps the cheap analytic normal: there are no visible
        // facets to remove and the lake covers most of the screen.
        normal = sdfNormal;
        if (abs(sdfNormal.y) < 0.999) {
            uint rootNode = rmRoots[nearestRoot].node;
            bool nonSurfaceStop;
            uint blendCell = rmFindNodeFromStack(rootNode, nearestNode, hitPos,
                                                 nonSurfaceStop);
            if (blendCell == RM_INVALID_NODE || nonSurfaceStop) blendCell = nearestNode;
            // Displacement/material payload is irrelevant here; only the
            // interpolated normal is consumed.
            RmSurfaceBlend waterBlend = rmBlendAtHit(rootNode, blendCell, hitPos,
                                                     hitPos, false);
            if (dot(waterBlend.normal, waterBlend.normal) > 1e-12) {
                normal = normalize(waterBlend.normal);
                if (dot(normal, rd) > 0.0) normal = -normal;
            }
        }
    } else {
        // Material / mapping payload of the hit cell. rmResolveHitShading()
        // reconstructs the same up-to-three-material barycentric blend the
        // raster TCS produces for the triangle under the hit, at the
        // undisplaced base point the raster TES samples.
        int material = max(nearestBrush, 0);
        uint rootNode = rmRoots[nearestRoot].node;
        solidHit = rmResolveHitShading(rootNode, nearestNode, material,
                                       hitPos, rd, nearestNormal);
        normal = solidHit.normal;
        rmWriteFragGlobals(hitPos, solidHit);
    }

    // ── True-displacement diagnostics ─────────────────────────────────────
    // These views are produced by the same march that shaded the hit, so they
    // show the actual traversal values (not a parallel approximation).
    if (!isWater && ubo.debugMode >= DEBUG_MODE_ORIGINAL_SDF_SURFACE &&
        ubo.debugMode <= DEBUG_MODE_SHADOW_LOD_MISSING) {
        float bound = max(solidHit.dispBound, 1.0e-6);
        int mode = ubo.debugMode;
        if (mode == DEBUG_MODE_ORIGINAL_SDF_SURFACE) {
            vec3 baseN = rmNodeNormal(nearestNode, hitPos);
            outColor = vec4(normalize(baseN) * 0.5 + 0.5, 1.0);
            return;
        }
        if (mode == DEBUG_MODE_DISPLACEMENT_MAGNITUDE) {
            float s = clamp(rmDebugDisplacement / bound, -1.0, 1.0);
            vec3 c = (s >= 0.0) ? mix(vec3(0.5), vec3(0.0, 1.0, 0.0), s)
                                : mix(vec3(0.5), vec3(1.0, 0.0, 0.0), -s);
            outColor = vec4(c, 1.0);
            return;
        }
        if (mode == DEBUG_MODE_DISPLACEMENT_BOUNDS) {
            // Green: the hit sits inside the conservative |disp| band.
            // Red: outside (the base distance property governs the step).
            float inside = step(abs(rmDebugDisplacement), bound + 1.0e-4);
            outColor = vec4(1.0 - inside, inside, 0.0, 1.0);
            return;
        }
        if (mode == DEBUG_MODE_DISPLACED_NORMALS) {
            outColor = vec4(normalize(normal) * 0.5 + 0.5, 1.0);
            return;
        }
        if (mode == DEBUG_MODE_DISPLACEMENT_ITERATIONS) {
            float t = clamp(float(rmDebugIterations) / 128.0, 0.0, 1.0);
            vec3 heat = mix(vec3(0.0, 0.0, 1.0), vec3(0.0, 1.0, 0.0), clamp(t * 2.0, 0.0, 1.0));
            heat = mix(heat, vec3(1.0, 0.0, 0.0), clamp(t * 2.0 - 1.0, 0.0, 1.0));
            outColor = vec4(heat, 1.0);
            return;
        }
        if (mode == DEBUG_MODE_DISPLACEMENT_STEP) {
            float px = rmDebugStep / max(rmPixelWorldSize(nearestT), 1.0e-6);
            float t = clamp(px / 16.0, 0.0, 1.0);
            vec3 heat = mix(vec3(0.0, 0.0, 1.0), vec3(0.0, 1.0, 0.0), clamp(t * 2.0, 0.0, 1.0));
            heat = mix(heat, vec3(1.0, 0.0, 0.0), clamp(t * 2.0 - 1.0, 0.0, 1.0));
            outColor = vec4(heat, 1.0);
            return;
        }
        if (mode == DEBUG_MODE_DISPLACEMENT_RESIDUAL) {
            float eps = rmHitEpsilon(rmNodeSize(nearestNode), nearestT);
            float t = clamp(rmDebugResidual / max(eps, 1.0e-6), 0.0, 1.0);
            vec3 heat = mix(vec3(0.0, 1.0, 0.0), vec3(1.0, 0.0, 0.0), t);
            outColor = vec4(heat, 1.0);
            return;
        }
        // Both SDF-shadow debug views trace the same ray from the hit (the
        // only difference is which value is displayed). ONE call site keeps
        // the inlined shadow march to a single copy — each extra site is a
        // full clone in the compiled fragment.
        const bool wantsShadowDebug =
            (mode == DEBUG_MODE_DISPLACEMENT_SHADOW) ||
            (mode >= DEBUG_MODE_PRIMARY_LOD && mode <= DEBUG_MODE_SHADOW_LOD_MISSING);
        float debugShadow = 0.0;
        if (wantsShadowDebug) {
            int shadowHint;
            debugShadow = solidShadowTrace(hitPos, normalize(normal),
                                           normalize(-ubo.lightDirection),
                                           shadowHint);
        }
        if (mode == DEBUG_MODE_DISPLACEMENT_SHADOW) {
            float steps = clamp(float(rmDebugShadowSteps) / 128.0, 0.0, 1.0);
            outColor = vec4(steps, debugShadow, 0.0, 1.0);
            return;
        }
        if (mode >= DEBUG_MODE_PRIMARY_LOD && mode <= DEBUG_MODE_SHADOW_LOD_MISSING) {
            // The shadow trace fills the inherited-LOD / missing-LOD telemetry.
            float shadow = debugShadow;
            float visibility = clamp(1.0 - shadow, 0.0, 1.0);
            float rootSize = max(rmNodeSize(rmRoots[nearestRoot].node), 1.0e-6);
            float primaryLevel = clamp(log2(rootSize /
                                            max(rmShadowDebugPrimaryLod, 1.0e-6)) / 12.0,
                                       0.0, 1.0);
            if (mode == DEBUG_MODE_PRIMARY_LOD) {
                outColor = vec4(rmLodHeat(primaryLevel), 1.0);
                return;
            }
            if (mode == DEBUG_MODE_SHADOW_LOD) {
                // Green = every sampled shadow cell equals the primary hit's
                // effective cell size; red = a different representation was
                // sampled (the explicit missing-LOD fallback).
                float ok = (rmShadowDebugLodMismatch == 0) ? 1.0 : 0.0;
                outColor = vec4(1.0 - ok, ok, 0.0, 1.0);
                return;
            }
            if (mode == DEBUG_MODE_SHADOW_VISIBILITY) {
                outColor = vec4(1.0 - visibility, visibility, 0.0, 1.0);
                return;
            }
            if (mode == DEBUG_MODE_SHADOW_DISTANCE) {
                float maxT = (ubo.shadowMaxDistance > 0.0)
                    ? ubo.shadowMaxDistance : max(ubo.farPlane, 1.0);
                float t = clamp(rmDebugShadowT / max(maxT, 1.0e-4), 0.0, 1.0);
                vec3 heat = mix(vec3(0.0, 1.0, 0.2), vec3(1.0, 0.0, 0.0), t);
                outColor = vec4(heat, 1.0);
                return;
            }
            // DEBUG_MODE_SHADOW_LOD_MISSING: red marks a sample/region where the
            // inherited cell size was not representable and the explicit
            // coarser fallback ran.
            float missing = (rmShadowDebugMissingLod != 0) ? 1.0 : 0.0;
            outColor = vec4(missing, 1.0 - missing, 0.0, 1.0);
            return;
        }
    }

    // Per-layer SDF inspection: tint the raymarched isosurface with the owning
    // layer's hue and overlay the leaf cell that produced the hit. This view
    // deliberately bypasses shading so the octree discretization (cell size,
    // per-leaf identity, pruned-node fallback, missing corners) is what the
    // image shows. Only the solid raymarch path can produce it (the mode
    // forces that path in MyApp).
    if (ubo.debugMode == DEBUG_MODE_OCTREE_SDF_RAYMARCH) {
        vec3 layerColor = rmLayerDebugColor(rmRoots[nearestRoot].layerId);
        float depth = rmCellDepth(rmRoots[nearestRoot].node, nearestNode);
        vec3 color = layerColor * (0.60 + 0.40 * depth);

        // Per-leaf identity so neighbouring cells are distinguishable even on
        // locally flat ground.
        color *= rmNodeIsLeaf(nearestNode) ? (0.70 + 0.30 * rmHash01(nearestNode)) : 0.55;

        // Leaf-cell outline: the edge of the cell's surface patch. The outer
        // lines are the shared cell edges, so the lattice exposes the cell size
        // without turning whole axis-aligned faces white.
        vec3 cell = rmCellLocal(nearestNode, hitPos);
        color = mix(color, vec3(1.0), 0.65 * rmCellEdge(cell));

        // Non-leaf hits only occur when a surface child was pruned by NODE_CAP
        // (or the stack budget ran out): the march falls back to this node's
        // trilinear field. Flag them magenta with a diagonal hatch so coarsened
        // regions cannot be mistaken for real leaf detail.
        if (!rmNodeIsLeaf(nearestNode)) {
            float hatch = step(0.5, fract((cell.x + cell.y + cell.z) * 8.0));
            color = mix(color, vec3(1.0, 0.05, 0.85), 0.55 + 0.20 * hatch);
        }

        // Cells with INFINITY corner sentinels interpolate over their finite
        // corners only; tint them blue by how much data is missing.
        int finiteCorners = 0;
        for (int c = 0; c < 8; ++c)
            finiteCorners += rmIsFinite(rmNodeSdf(nearestNode, c)) ? 1 : 0;
        if (finiteCorners < 8) {
            float missing = float(8 - finiteCorners) / 8.0;
            color = mix(color, vec3(0.10, 0.40, 1.00), 0.55 * missing);
        }

        outColor = vec4(clamp(color, 0.0, 1.0), 1.0);
        return;
    }

    // Raymarch hit LOD: one hue per stored-cell level of the accepted hit.
    // Level 0 is the layer root and each subdivision adds one, so the flat
    // colour bands show exactly which LOD the distance gate (solid) or
    // RM_WATER_LOD_SCALE (water) stopped the descent at. Adjacent bands differ
    // by a factor of two in cell size.
    if (ubo.debugMode == DEBUG_MODE_HIT_LOD) {
        const float rootSize =
            max(rmNodeSize(rmRoots[nearestRoot].node), 1.0e-6);
        const float hitSize = max(rmNodeSize(nearestNode), 1.0e-6);
        const float level = clamp(log2(rootSize / hitSize), 0.0, 24.0);
        // The eight hues repeat every eight levels; darkening with the absolute
        // level keeps a deep (fine) cell from looking like a shallow one.
        vec3 levelColor =
            rmLevelColor(level) * (0.45 + 0.55 * clamp(level / 24.0, 0.0, 1.0));
        // Non-leaf hits are the pruned/stack-exhausted fallback: hatch them so
        // a coarsened region cannot be mistaken for a real leaf level.
        if (!rmNodeIsLeaf(nearestNode)) {
            const vec3 cell = rmCellLocal(nearestNode, hitPos);
            const float hatch =
                step(0.5, fract((cell.x + cell.y + cell.z) * 8.0));
            levelColor = mix(levelColor, vec3(1.0), 0.35 + 0.35 * hatch);
        }
        outColor = vec4(levelColor, 1.0);
        return;
    }

    // Water layers: the octree stores the water volume, so the marched hit is
    // its top surface. Shade it with the same wind-driven swell + raymarched
    // reflection/refraction response as the raster water surface. The SDF path
    // traces both lobes through the octree itself (no screen-space/previ-
    // ous-frame dependency).
    if (isWater) {
        WaterParamsNamed wp = waterParamsNamed(waterParams[0]);
        vec3 N = normalize(normal);
        vec3 V = -rd;
        // Wind-driven swell: animated interface normal + a small upward-only
        // surface offset (the flat SDF plane carries the same wave motion the
        // raster TES/FS produce from the shared fBm wind field).
        // Screen-space footprint of this pixel on the water plane: the wave
        // field's analytic AA fades any swell band that would alias (the
        // raster path passes dFdx/dFdy; ray hits have no such derivatives, so
        // use the distance and the projection's pixel angle instead).
        float hitDist = length(hitPos - ubo.viewPosition);
        float pixelAngle = 2.0 / max(abs(ubo.viewProjection[1][1]) *
                                     max(pc.viewport.y, 1.0), 1e-6);
        vec2 waveStep = vec2(hitDist * pixelAngle);
        // Same ripple-detail LOD band as the raster surface (WaterSurface.glsl).
        float waveDetail = 1.0 - smoothstep(200.0, 1000.0, hitDist);
        RmWaterSurface wave = rmWaterSurface(wp, hitPos, N, waveDetail,
                                             vec2(waveStep.x, 0.0),
                                             vec2(0.0, waveStep.y));
        vec3 Nw = wave.normal;
        if (!(dot(Nw, Nw) > 0.25)) Nw = N;
        // Never push the mirror origin below the flat interface: a trough
        // below a shallow bed would start the secondary ray inside terrain and
        // produce holes/speckles.
        vec3 shadePos = hitPos + N * min(max(wave.height, 0.0), 1.0);
        // nearestT is the accepted camera-ray distance from the traversal, so
        // the body bounds both secondary lobes without recomputing it (the
        // local hitDist above stays as-is: it feeds the wave footprint, and
        // reusing nearestT there would perturb the near-water AA by rounding).
        vec3 color = shadeRaymarchWaterSDF(wp, hitPos, shadePos, N, Nw, V,
                                           nearestT);
        // Sun specular highlight (the raster water adds it separately).
        vec3 toSun = normalize(-ubo.lightDirection);
        vec3 halfDir = normalize(toSun + V);
        float spec = pow(max(dot(Nw, halfDir), 0.0), max(wp.specularPower, 1.0)) *
                     max(wp.specularIntensity, 0.0);
        color += vec3(1.0, 0.97, 0.90) * spec;
        if (any(isnan(color)) || any(isinf(color))) color = wp.waterColor;
        outColor = vec4(clamp(color, 0.0, 1.0), 1.0);
        return;
    }

    outColor = vec4(0.0);
    // Zero override: shadeSolidSurface derives the facet normal from the
    // marched hit positions, exactly like the raster path derives it from the
    // displaced triangle positions (triplanar sign/weights match).
    shadeSolidSurface(vec3(0.0));

    // One-bounce diffuse GI is applied AFTER the shared shading body: this is
    // the single GI call site, so the bounce march is not duplicated into the
    // primary / water-bed / water-reflection inlines of shadeSolidSurface.
    // Only the normal view gets it (every debug view returns its own colour).
#ifndef OCTREE_NO_DIFFUSE_GI
    if (ubo.debugMode == 0 && ubo.diffuseGIEnabled != 0u) {
        outColor.rgb += solidIndirectDiffuse(fragPosWorld, fragIndirectNormal,
                                             fragIndirectAlbedo, fragIndirectAO);
    }
#endif
}

#endif // OCTREE_RAYMARCH_SHADE_BODY_GLSL
