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

#include "../../includes/octree/RaymarchPrelude.glsl"

// Set=3: hit record produced by OctreeRaymarchTrace.frag this frame.
layout(set = 3, binding = 0) uniform sampler2D hitRecordPosT;
layout(set = 3, binding = 1) uniform sampler2D hitRecordNormalNode;
layout(set = 3, binding = 2) uniform sampler2D hitRecordMeta;

#define OCTREE_SOLID_ONLY_SHADE 1
#include "../../includes/octree/RaymarchShadeBody.glsl"

void main() {
    ivec2 px = ivec2(gl_FragCoord.xy);

    // Read every channel before the discard so the surviving lanes of a quad
    // see the same values they would in the single-pass shader (the shading
    // body differentiates fragPosWorld, which is now a fetched value).
    vec4 posT = texelFetch(hitRecordPosT, px, 0);
    vec4 normalNode = texelFetch(hitRecordNormalNode, px, 0);
    vec4 meta = texelFetch(hitRecordMeta, px, 0);

    // flags bit 0 = HIT. The record attachments are CLEARed with the pass, so
    // a pixel the traversal discarded reads back 0 and is skipped here too.
    if (meta.z < 0.5) discard;

    vec3 hitPos = posT.xyz;
    float nearestT = posT.w;
    vec3 nearestNormal = normalNode.xyz;
    uint nearestNode = uint(normalNode.w + 0.5);
    uint nearestRoot = uint(meta.x + 0.5);
    int nearestBrush = int(meta.y);

    // Restore the traversal pass's march-iteration telemetry. The value is set
    // on the same acceptance path as the rest of the record, so it describes
    // this hit; meta.w is 0 for a cleared (miss) pixel, which already
    // discarded above.
    rmDebugIterations = int(meta.w + 0.5);

    // Primary-march step heat (T1). The split trace keeps this counter in the
    // record, so the view deliberately stays on the split pair
    // (needsMarchTelemetry() does NOT list it). Ramp: blue -> green -> red over
    // rmDebugIterations / 1024, the default RM_MAX_STEPS budget. The divisor is
    // fixed at 1024 so 1024/512/256 captures are directly comparable: a lower
    // budget fills only the blue/green part of the ramp. Misses never reach
    // this point (they discard above), so sky pixels keep the sky pass.
    if (ubo.debugMode == DEBUG_MODE_PRIMARY_MARCH_ITERATIONS) {
        float t = clamp(float(rmDebugIterations) / 1024.0, 0.0, 1.0);
        vec3 heat = mix(vec3(0.0, 0.0, 1.0), vec3(0.0, 1.0, 0.0),
                        clamp(t * 2.0, 0.0, 1.0));
        heat = mix(heat, vec3(1.0, 0.0, 0.0), clamp(t * 2.0 - 1.0, 0.0, 1.0));
        outColor = vec4(heat, 1.0);
        return;
    }

    // Reconstruct the identical camera ray the traversal used (same formula,
    // same push-constant extent, same pixel), so every shading input matches
    // the single-pass path bit for bit.
    vec2 extent = max(pc.viewport.xy, vec2(1.0));
    vec2 ndc = gl_FragCoord.xy / extent * 2.0 - 1.0;
    vec4 farPoint = ubo.invViewProjection * vec4(ndc, 1.0, 1.0);
    if (abs(farPoint.w) < 1e-8) discard;
    vec3 ro = ubo.viewPosition;
    vec3 rd = normalize(farPoint.xyz / farPoint.w - ro);

    rmShadeResolvedHit(ro, rd, hitPos, nearestT, nearestNode, nearestRoot,
                       nearestBrush, nearestNormal);
}
