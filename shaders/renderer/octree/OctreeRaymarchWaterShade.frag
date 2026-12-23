#version 460

// ── Octree SDF raymarcher: water shading pass ──────────────────────────────
// Companion to OctreeRaymarchShade.frag: the solid shading pipeline compiles
// solid-only (primary solid shading, shadow march, GI and opacity layers);
// this pipeline compiles water-only (interface normal, wind swell, refraction
// and reflection SDF lobes + water composition). Splitting the two heavy paths
// into separate specialised pipelines keeps each shader's call graph small,
// which is essential on RADV where the monolithic combined module's cold
// compile/optimization used to consume many gigabytes of RAM.
//
// Both passes read the same set-3 hit record + visibility map, use the same
// layout/push constants, have depth test and depth write disabled, and discard
// pixels owned by the other path, so their writes are disjoint.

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
#include "../../includes/octree/RaymarchWaterSurface.glsl"
#include "../../includes/octree/RaymarchSolidRoots.glsl"

layout(set = 3, binding = 0) uniform sampler2D hitRecordPosT;
layout(set = 3, binding = 1) uniform sampler2D hitRecordNormalNode;
layout(set = 3, binding = 2) uniform sampler2D hitRecordMeta;

#define OCTREE_WATER_ONLY_SHADE 1
#include "../../includes/octree/RaymarchShadeBody.glsl"

void main() {
    ivec2 px = ivec2(gl_FragCoord.xy);

    // Read every channel before any control flow so the surviving lanes of a
    // quad see the same values they would in the single-pass shader (the
    // shading body differentiates fragPosWorld, which is now a fetched value).
    vec4 posT = texelFetch(hitRecordPosT, px, 0);
    vec4 normalNode = texelFetch(hitRecordNormalNode, px, 0);
    vec4 meta = texelFetch(hitRecordMeta, px, 0);

    // Keep the quad lanes of a water hit boundary alive by cloning a
    // neighbouring water hit's record and camera ray: killing them before
    // shading leaves the surviving lanes' implicit texture LODs and
    // derivatives reading undefined helper-lane values, while an unrelated
    // stand-in record takes different material branches and reintroduces the
    // same undefined helper reads. An all-miss quad discards together via
    // fwidth(ownHit).
    const uint ownRoot = uint(meta.x + 0.5);
    const uint maxRoots = min(pc.rootCount, uint(RM_MAX_ROOTS));
    // Dynamic SDF hits are solid geometry owned by the solid shading pipeline;
    // never let the water pass claim them even when root 0 is a water layer.
    const bool ownDynamic = meta.z >= 2.5;
    const uint ownKind = (!ownDynamic && meta.z >= 0.5 && ownRoot < maxRoots)
        ? rmRoots[ownRoot].kind : 3u;
    const bool ownHit = ownKind == 1u;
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
                if (nm.z < 0.5 || nm.z >= 2.5) continue;
                const uint nr = uint(nm.x + 0.5);
                if (nr >= maxRoots || rmRoots[nr].kind != 1u) continue;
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

    rvHelperInvocation = !ownHit;
    rmShadeResolvedHit(ro, rd, hitPos, nearestT, nearestNode, nearestRoot,
                       nearestBrush, nearestNormal);
    rvHelperInvocation = false;
    if (!ownHit) discard;
}
