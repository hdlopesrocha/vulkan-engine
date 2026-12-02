#version 460

// ── Octree SDF raymarcher: shading pass (R1 pass 2) ────────────────────────
// Second pipeline of the split: a full-screen fragment that reads the hit
// record written by OctreeRaymarchTrace.frag and runs the SAME post-hit code
// the single-pass shader runs (RaymarchShadeBody.glsl::rmShadeResolvedHit):
// the water interface normal blend, the solid material / ring / brush
// reconstruction, the displacement diagnostics, the LOD-locked sun-shadow
// march inside shadeSolidSurface() and the water composition.
//
// The pass does not touch the depth attachment: pass 1 already wrote
// gl_FragDepth for exactly these pixels, and this pipeline is created with
// depth test and depth write disabled (a LESS test against the equal value
// already in the buffer would reject every fragment). Misses (flags bit 0
// clear) discard, so the CLEARed solid colour behind them stays visible.
//
// The record textures are separate per-frame-in-flight images bound to set 3;
// sets 0/1/2 are the engine's existing main/brush/octree layouts, unchanged.

#include "../../includes/octree/RaymarchPrelude.glsl"

// Set=3: hit record produced by OctreeRaymarchTrace.frag this frame.
layout(set = 3, binding = 0) uniform sampler2D hitRecordPosT;
layout(set = 3, binding = 1) uniform sampler2D hitRecordNormalNode;
layout(set = 3, binding = 2) uniform sampler2D hitRecordMeta;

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
