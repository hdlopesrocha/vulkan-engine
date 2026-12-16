// Solid terrain TCS (included by SolidRenderer.tesc). Requires: ubo, locations,
// materials[] (ubo.glsl). Defines the stage's main().

layout(vertices = 3) out;


// Pass through per-vertex varyings from vertex shader
// (VARY_COLOR removed, perf report 21 H7: unread by every solid FS)
layout(location = VARY_UV) in vec2 pc_inUV[];
layout(location = VARY_NORMAL) in vec3 pc_inNormal[];
layout(location = VARY_POSWORLD) in vec3 pc_inPosWorld[];
layout(location = VARY_BRUSHPATCH) in int pc_inBrushIndex[];
layout(location = VARY_TEXTURETYPE) in int pc_inTextureType[];
layout(location = VARY_LOCALPOS) in vec3 pc_inLocalPos[];
layout(location = VARY_LOCALNORMAL) in vec3 pc_inLocalNormal[];
layout(location = VARY_HSV) in vec3 pc_inHSV[];


layout(location = VARY_UV) out vec2 tc_fragUV[];
layout(location = VARY_NORMAL) out vec3 tc_fragNormal[];
layout(location = VARY_POSWORLD) out vec3 tc_fragPosWorld[];
layout(location = VARY_BRUSHPATCH) flat out ivec3 tc_fragBrushIndex[];
layout(location = VARY_TEXTURETYPE) flat out ivec3 tc_fragTextureTypes[];
layout(location = VARY_LOCALPOS) out vec3 tc_fragLocalPos[];
layout(location = VARY_LOCALNORMAL) out vec3 tc_fragLocalNormal[];
layout(location = VARY_TEXWEIGHTS) out vec3 tc_fragTexWeights[];
layout(location = VARY_HSV) out vec3 tc_fragHSV[];


// Compute tessellation factor for a single edge.  All inputs come from the
// edge's own two vertex positions and brush indices, guaranteeing that two
// adjacent patches visiting their shared edge always compute the same outer
// tessellation level — the necessary condition for crack-free LOD transitions.
float computeEdgeTess(vec3 a, vec3 b, int brushA, int brushB) {
    // Deterministic edge material: pick the lower non-negative brush index.
    // min() is symmetric, so both adjacent patches — which may list the
    // shared edge's vertices in opposite order — select the same material.
    int edgeBrush;
    if (brushIsValid(brushA) && brushIsValid(brushB)) edgeBrush = min(brushA, brushB);
    else if (brushIsValid(brushA)) edgeBrush = brushA;
    else if (brushIsValid(brushB)) edgeBrush = brushB;
    else edgeBrush = 0;

    float nearDist = ubo.tessNearDist;
    float farDist  = ubo.tessFarDist;
    float factor_g = ubo.tessellationFactor;

    // Per-edge tessellation enable: if globally off or this edge's material
    // does not request tessellation, return 1.0.  Both adjacent patches
    // compute the same edgeBrush so they reach the same decision.
    if (ubo.tessellationEnabled == 0u || !materialNamed(materials[brushBaseIndex(edgeBrush)]).mappingEnabled)
        return 1.0;

    float minLevel = materialNamed(materials[brushBaseIndex(edgeBrush)]).minLevel * factor_g;
    float maxLevel = materialNamed(materials[brushBaseIndex(edgeBrush)]).maxLevel * factor_g;
    float matBoost = materialNamed(materials[brushBaseIndex(edgeBrush)]).tessLevel;

    float da = length(a - ubo.viewPosition);
    float db = length(b - ubo.viewPosition);
    float d  = min(da, db);
    float t  = clamp(1.0 - smoothstep(nearDist, farDist, d), 0.0, 1.0);
    return mix(minLevel, maxLevel, t) + matBoost * t;
}

void main() {
    // Pass through per-vertex data to evaluation stage
    tc_fragUV[gl_InvocationID] = pc_inUV[gl_InvocationID];
    tc_fragNormal[gl_InvocationID] = pc_inNormal[gl_InvocationID];
    tc_fragPosWorld[gl_InvocationID] = pc_inPosWorld[gl_InvocationID];


    // Compress the patch's texture indices into up to three unique slots.
    // Discard -1 (underground) brush indices so they never contribute texture.
    int i0 = pc_inBrushIndex[0];
    int i1 = pc_inBrushIndex[1];
    int i2 = pc_inBrushIndex[2];

    int u0 = brushIsValid(i0) ? i0 : -1;
    int u1 = -1;
    int u2 = -1;
    if (brushIsValid(i1) && i1 != u0) u1 = i1;
    if (brushIsValid(i2) && i2 != u0 && i2 != u1) u2 = i2;

    // Store the unique indices (use -1 for empty slots)
    tc_fragBrushIndex[gl_InvocationID] = ivec3(u0, u1, u2);

    // Carry the texture-coordinate technique of each unique slot, parallel to
    // the brush slots above (same patch-uniform value on every invocation).
    tc_fragTextureTypes[gl_InvocationID] = ivec3(
        brushIsValid(i0) ? pc_inTextureType[0] : 0,
        (brushIsValid(i1) && i1 != u0) ? pc_inTextureType[1] : 0,
        (brushIsValid(i2) && i2 != u0 && i2 != u1) ? pc_inTextureType[2] : 0);

    // Map this corner's barycentric basis into the matching unique-slot.
    // Vertices with brushIndex < 0 (underground) get zero weight so they
    // never bleed the fallback material (index 0 = bricks) into the blend.
    int myIdx = pc_inBrushIndex[gl_InvocationID];
    vec3 texWeights = vec3(0.0);
    if (brushIsValid(myIdx)) {
        if (myIdx == u0) texWeights.x = 1.0;
        else if (myIdx == u1) texWeights.y = 1.0;
        else if (myIdx == u2) texWeights.z = 1.0;
    }

    tc_fragHSV[gl_InvocationID] = pc_inHSV[gl_InvocationID];
    tc_fragTexWeights[gl_InvocationID] = texWeights;
    tc_fragLocalPos[gl_InvocationID] = pc_inLocalPos[gl_InvocationID];
    tc_fragLocalNormal[gl_InvocationID] = pc_inLocalNormal[gl_InvocationID];
    // tangents are computed in the fragment shader for triplanar mapping

    // Per-edge tessellation (perf report 21 H8): patch-constant work, so
    // invocation 0 computes it once; the other invocations skip it. (No
    // shared-memory broadcast: TCS has no cross-invocation communication in
    // Vulkan GLSL, and none is needed — see the heat note below.) All
    // material lookups and distance computations still use only the edge's
    // own two vertex positions and brush indices, so both adjacent patches
    // sharing an edge always produce identical outer levels — no LOD crack
    // seams.
    //   Outer0 = edge opposite v0 = edge (v1, v2)
    //   Outer1 = edge opposite v1 = edge (v2, v0)
    //   Outer2 = edge opposite v2 = edge (v0, v1)
    if (gl_InvocationID == 0) {
        vec3 p0 = pc_inPosWorld[0];
        vec3 p1 = pc_inPosWorld[1];
        vec3 p2 = pc_inPosWorld[2];
        float outer0 = computeEdgeTess(p1, p2, pc_inBrushIndex[1], pc_inBrushIndex[2]);
        float outer1 = computeEdgeTess(p2, p0, pc_inBrushIndex[2], pc_inBrushIndex[0]);
        float outer2 = computeEdgeTess(p0, p1, pc_inBrushIndex[0], pc_inBrushIndex[1]);
        float inner  = max(max(outer0, outer1), outer2);
        gl_TessLevelOuter[0] = outer0;
        gl_TessLevelOuter[1] = outer1;
        gl_TessLevelOuter[2] = outer2;
        gl_TessLevelInner[0] = inner;
    }

    // NOTE (H8): the tessellation-level debug varying lived here as a
    // per-invocation write of patch-uniform data, which is exactly why the
    // edge block could never be guarded naively. It moved to the TES, which
    // reads the TCS levels as patch inputs (see solid_tese.glsl) — same
    // value, no per-invocation recompute, no barrier needed.
}