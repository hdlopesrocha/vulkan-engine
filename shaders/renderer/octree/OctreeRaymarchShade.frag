#version 460

// ── Octree SDF raymarcher: solid shading pass (R1 pass 2a) ─────────────────
// First of the two shading pipelines: a full-screen fragment that reads the
// hit record written by OctreeRaymarchTrace.frag and runs the shared post-hit
// code (RaymarchShadeBody.glsl::rmShadeResolvedHit) for SOLID pixels only;
// water pixels discard here and are shaded by OctreeRaymarchWaterShade.frag.
// The solid path compiles the material/ring/brush reconstruction, the
// displacement diagnostics, the LOD-locked sun-shadow march inside
// shadeSolidSurface(), optional GI and the transparent continuation.
//
// The pass does not touch the depth attachment: pass 1 already wrote
// gl_FragDepth for exactly these pixels, and this pipeline is created with
// depth test and depth write disabled (a LESS test against the equal value
// already in the buffer would reject every fragment). Misses (flags bit 0
// clear) discard, so the CLEARed solid colour behind them stays visible.
//
// The record's meta.w is the accepted primary march's step count
// (rmDebugIterations). It is restored into the prelude's global before
// rmShadeResolvedHit() and drives DEBUG_MODE_PRIMARY_MARCH_ITERATIONS. Every
// other march-local counter belongs to the march-only telemetry module
// (OctreeRaymarchTelemetry.frag); there is no monolithic fallback.
//
// The record textures are separate per-frame-in-flight images bound to set 3;
// sets 0/1/2 are the engine's existing main/brush/octree layouts, unchanged.

// Shading passes resolve the visible final-field normal once in
// rmResolveHitShading(); hit-acceptance helpers keep a cheap fallback normal.
#define OCTREE_SHADING_PASS 1
#include "../../includes/octree/RaymarchPrelude.glsl"
#include "../../includes/octree/RaymarchField.glsl"
#include "../../includes/octree/RaymarchHitRing.glsl"
#include "../../includes/octree/RaymarchDebugHelpers.glsl"
#include "../../includes/octree/RaymarchRootSchedule.glsl"
#include "../../includes/octree/RaymarchRefine.glsl"
#include "../../includes/octree/RaymarchHitAccept.glsl"
#include "../../includes/octree/RaymarchHitResolve.glsl"
#include "../../includes/octree/RaymarchCompactTrace.glsl"
#include "../../includes/octree/RaymarchGI.glsl"
#include "../../includes/octree/RaymarchShadow.glsl"
#ifndef OCTREE_STADIUM_COMPACT_SHADE
#include "../../includes/octree/RaymarchDynamicShade.glsl"
#endif

// Set=3: hit record produced by OctreeRaymarchTrace.frag this frame.
layout(set = 3, binding = 0) uniform sampler2D hitRecordPosT;
layout(set = 3, binding = 1) uniform sampler2D hitRecordNormalNode;
layout(set = 3, binding = 2) uniform sampler2D hitRecordMeta;

#define OCTREE_SOLID_ONLY_SHADE 1
#include "../../includes/octree/RaymarchShadeBody.glsl"

void main() {
    ivec2 px = ivec2(gl_FragCoord.xy);

    // Read every channel before any control flow so the surviving lanes of a
    // quad see the same values they would in the single-pass shader (the
    // shading body differentiates fragPosWorld, which is now a fetched value).
    vec4 posT = texelFetch(hitRecordPosT, px, 0);
    vec4 normalNode = texelFetch(hitRecordNormalNode, px, 0);
    vec4 meta = texelFetch(hitRecordMeta, px, 0);

    // Keep the quad lanes of a solid hit boundary alive by cloning a
    // neighbouring solid hit's record and camera ray: killing them before
    // shading leaves the surviving lanes' implicit texture LODs and
    // derivatives reading undefined helper-lane values, while an unrelated
    // stand-in record takes different material branches and reintroduces the
    // same undefined helper reads. An all-miss quad discards together via
    // fwidth(ownHit).
    const uint ownRoot = uint(meta.x + 0.5);
    const uint maxRoots = min(pc.rootCount, uint(RM_MAX_ROOTS));
    const bool ownDynamic = meta.z >= 2.5;
    const uint ownKind = (!ownDynamic && meta.z >= 0.5 && ownRoot < maxRoots)
        ? rmRoots[ownRoot].kind : 3u;
    const bool ownHit = ownDynamic || ownKind == 0u;
    const float ownHitF = ownHit ? 1.0 : 0.0;
    if (!ownHit && fwidth(ownHitF) < 0.5) discard;

    vec4 selPosT = posT;
    vec4 selNormalNode = normalNode;
    vec4 selMeta = meta;
    ivec2 selPx = px;
    if (!ownHit) {
        const ivec2 quad = px & ~ivec2(1);
        const ivec2 vpMax = max(ivec2(pc.viewport.xy), ivec2(1)) - ivec2(1);
        bool found = false;
        for (int oy = 0; oy < 2 && !found; ++oy) {
            for (int ox = 0; ox < 2 && !found; ++ox) {
                const ivec2 np = clamp(quad + ivec2(ox, oy),
                                       ivec2(0), vpMax);
                if (np == px) continue;
                const vec4 nm = texelFetch(hitRecordMeta, np, 0);
                if (nm.z < 0.5) continue;
                const bool ndyn = nm.z >= 2.5;
                const uint nr = uint(nm.x + 0.5);
                if (!ndyn && (nr >= maxRoots || rmRoots[nr].kind != 0u))
                    continue;
                selPx = np;
                selMeta = nm;
                selPosT = texelFetch(hitRecordPosT, np, 0);
                selNormalNode = texelFetch(hitRecordNormalNode, np, 0);
                found = true;
            }
        }
        if (!found) discard;
    }

    // Reconstruct the selected lane's camera ray (same formula, same
    // push-constant extent) so hit lanes match the single-pass path and helper
    // lanes reproduce the neighbouring hit's shading inputs exactly.
    vec2 extent = max(pc.viewport.xy, vec2(1.0));
    vec2 ndc = (vec2(selPx) + 0.5) / extent * 2.0 - 1.0;
    vec4 farPoint = ubo.invViewProjection * vec4(ndc, 1.0, 1.0);
    if (abs(farPoint.w) < 1e-8) discard;
    vec3 ro = ubo.viewPosition;
    vec3 rd = normalize(farPoint.xyz / farPoint.w - ro);

    vec3 hitPos = selPosT.xyz;
    float nearestT = selPosT.w;
    vec3 nearestNormal = selNormalNode.xyz;
    uint nearestNode = uint(selNormalNode.w + 0.5);
    uint nearestRoot = uint(selMeta.x + 0.5);
    int nearestBrush = int(selMeta.y);
    rmDebugIterations = int(selMeta.w + 0.5);

    if (ubo.debugMode == DEBUG_MODE_PRIMARY_MARCH_ITERATIONS) {
        if (!ownHit) discard;
        float t = clamp(float(rmDebugIterations) / 1024.0, 0.0, 1.0);
        vec3 heat = mix(vec3(0.0, 0.0, 1.0), vec3(0.0, 1.0, 0.0),
                        clamp(t * 2.0, 0.0, 1.0));
        heat = mix(heat, vec3(1.0, 0.0, 0.0), clamp(t * 2.0 - 1.0, 0.0, 1.0));
        outColor = vec4(heat, 1.0);
        return;
    }

    if (selMeta.z >= 2.5) {
        rvHelperInvocation = !ownHit;
        const uint dynBody = uint(selNormalNode.w + 0.5);
#ifdef OCTREE_STADIUM_COMPACT_SHADE
        const vec3 dynColor = vec3(0.02);
#else
        const vec3 dynColor = rmShadeDynamicHit(hitPos, nearestNormal,
                                                dynBody, nearestBrush, rd);
#endif
        outColor = vec4(dynColor, 1.0);
        rvHelperInvocation = false;
        if (!ownHit) discard;
        return;
    }
    rvHelperInvocation = !ownHit;
    rmShadeResolvedHit(ro, rd, hitPos, nearestT, nearestNode, nearestRoot,
                       nearestBrush, nearestNormal);
    rvHelperInvocation = false;
    if (!ownHit) discard;
}
