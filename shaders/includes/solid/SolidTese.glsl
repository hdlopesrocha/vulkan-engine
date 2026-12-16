// Solid terrain TES (included by SolidRenderer.tese). Requires: ubo, locations,
// textures, common, displacement. Defines the stage's main().

layout(triangles, equal_spacing, cw) in;


// Inputs from TCS (per-vertex arrays). SHADOW_PASS (perf report 21 H4) keeps
// only the displacement inputs: the depth-only fragment shader consumes
// VARY_POSWORLD alone, so color/uv/normal varyings, the sharp-face normal,
// the light-space position and the tess-level feed are compiled out (~40
// flops/vertex of dead interpolation + VGPR/LDS pressure). Displacement
// itself is preserved exactly, so shadow depths match the main pass.
#ifdef SHADOW_PASS
layout(location = VARY_LOCALPOS) in vec3 tc_fragLocalPos[]; // local-space position
layout(location = VARY_LOCALNORMAL) in vec3 tc_fragLocalNormal[];
layout(location = VARY_UV) in vec2 tc_fragUV[];
layout(location = VARY_BRUSHPATCH) flat in ivec3 tc_fragBrushIndex[];
layout(location = VARY_TEXTURETYPE) flat in ivec3 tc_fragTextureTypes[];
layout(location = VARY_TEXWEIGHTS) in vec3 tc_fragTexWeights[];
#else
// Inputs from TCS (per-vertex arrays)
// (VARY_COLOR removed, perf report 21 H7: unread by every solid FS)

layout(location = VARY_UV) in vec2 tc_fragUV[];
layout(location = VARY_NORMAL) in vec3 tc_fragNormal[]; // keep for compatibility (world-space if provided)
layout(location = VARY_POSWORLD) in vec3 tc_fragPosWorld[]; // world pos passed through by TCS (not used for displacement)
layout(location = VARY_BRUSHPATCH) flat in ivec3 tc_fragBrushIndex[];
layout(location = VARY_TEXTURETYPE) flat in ivec3 tc_fragTextureTypes[];
layout(location = VARY_LOCALPOS) in vec3 tc_fragLocalPos[]; // local-space position
layout(location = VARY_LOCALNORMAL) in vec3 tc_fragLocalNormal[];
layout(location = VARY_TEXWEIGHTS) in vec3 tc_fragTexWeights[];
layout(location = VARY_HSV) in vec3 tc_fragHSV[];
#endif

#ifdef SHADOW_PASS
// Outputs to the depth-only fragment shader (position only).
layout(location = VARY_POSWORLD) out vec3 fragPosWorld;
#else
// Outputs to fragment shader (match SolidRenderer.frag inputs)
// (VARY_COLOR removed, perf report 21 H7)

layout(location = VARY_UV) out vec2 fragUV;
layout(location = VARY_NORMAL) out vec3 fragNormal; // world-space normal
layout(location = VARY_POSWORLD) out vec3 fragPosWorld;
layout(location = VARY_BRUSHPATCH) flat out ivec3 fragTexIndices;
layout(location = VARY_TEXTURETYPE) flat out ivec3 fragTextureTypes;
layout(location = VARY_LOCALPOS) out vec3 fragPosWorldNotDisplaced;
layout(location = VARY_SHARPNORMAL) out vec3 fragSharpNormal; // face normal computed from triangle corners (sharp)
layout(location = VARY_TEXWEIGHTS) out vec3 fragTexWeights;
layout(location = VARY_HSV) out vec3 fragHSV;
layout(location = VARY_DEBUG) out vec3 fragTessLevel;
#endif






void main() {
    // The engine has no raster shadow pass anymore: this interface is used by
    // the regular solid graph only.
    const bool isDepthPass = false;

    // barycentric coordinates
    vec3 bc = gl_TessCoord;

    // Interpolate local-space position and normal
    vec3 localPos = tc_fragLocalPos[0] * bc.x + tc_fragLocalPos[1] * bc.y + tc_fragLocalPos[2] * bc.z;
    vec3 localNormal = normalize(tc_fragLocalNormal[0] * bc.x + tc_fragLocalNormal[1] * bc.y + tc_fragLocalNormal[2] * bc.z);
    vec2 uv = tc_fragUV[0] * bc.x + tc_fragUV[1] * bc.y + tc_fragUV[2] * bc.z;
    ivec3 rawIndices = tc_fragBrushIndex[0];
    ivec3 texIndices = ivec3(
        brushIsValid(rawIndices.x) ? rawIndices.x : 0,
        brushIsValid(rawIndices.y) ? rawIndices.y : 0,
        brushIsValid(rawIndices.z) ? rawIndices.z : 0);
    ivec3 texTypes = tc_fragTextureTypes[0];
    vec3 weights = tc_fragTexWeights[0] * bc.x + tc_fragTexWeights[1] * bc.y + tc_fragTexWeights[2] * bc.z;
#ifndef SHADOW_PASS
    vec3 hsv = tc_fragHSV[0] * bc.x + tc_fragHSV[1] * bc.y + tc_fragHSV[2] * bc.z;
#endif


    // Calculate position with displacement (needed for both passes)
    vec3 worldNormal = normalize(localNormal);
    vec4 worldPos = vec4(localPos, 1.0);
    
    float mappingFlag = float(materialNamed(materials[brushBaseIndex(texIndices.x)]).mappingEnabled) * weights.x + float(materialNamed(materials[brushBaseIndex(texIndices.y)]).mappingEnabled) * weights.y + float(materialNamed(materials[brushBaseIndex(texIndices.z)]).mappingEnabled) * weights.z;
    mappingFlag *= float(ubo.tessellationEnabled);
    vec3 displacedLocalPos = mappingFlag > 0.5 ? applyDisplacement(localPos, localNormal, worldPos.xyz, worldNormal, uv, texIndices, texTypes, weights) : localPos;
    
    gl_Position = ubo.viewProjection * vec4(displacedLocalPos, 1.0);

#ifdef SHADOW_PASS
    // Shadow-only outputs (see the interface note above): world position
    // alone. The displacement prelude above is byte-identical to the full
    // path, so shadow depths match the main pass exactly.
    fragPosWorld = displacedLocalPos;
#else
    if (isDepthPass) {
        // Depth pass: set dummy outputs (fragment shader early-returns anyway)
        fragUV = vec2(0.0);
        fragNormal = vec3(0.0);
        fragTexIndices = ivec3(0);
        fragTextureTypes = ivec3(0);
        fragTexWeights = vec3(0.0);
        fragPosWorld = vec3(0.0);
        fragPosWorldNotDisplaced = vec3(0.0);
        fragSharpNormal = vec3(0.0);
        fragHSV = vec3(0.0);
        fragTessLevel = vec3(0.0);
    } else {
        // Full pass: calculate all outputs for shading
        fragHSV = hsv;
        // H8: tessellation heat from the TCS levels directly (patch inputs
        // gl_TessLevelOuter/Inner carry the exact TCS-written values): same
        // max chain the TCS interpolation produced, now evaluated once per
        // TES vertex instead of redundantly per TCS invocation.
        fragTessLevel = vec3(clamp(max(max(gl_TessLevelOuter[0], gl_TessLevelOuter[1]),
                                        max(gl_TessLevelOuter[2], gl_TessLevelInner[0])) / 16.0, 0.0, 4.0));
        
        fragPosWorldNotDisplaced = worldPos.xyz;
        worldPos = vec4(displacedLocalPos, 1.0);
        fragPosWorld = worldPos.xyz;
        
        fragUV = uv;
        fragTexIndices = texIndices;
        fragTextureTypes = texTypes;
        fragTexWeights = weights;
        fragNormal = normalize(localNormal);

        // Compute explicit face (sharp) normal from triangle corners
        vec3 p0_sh = tc_fragLocalPos[0];
        vec3 p1_sh = tc_fragLocalPos[1];
        vec3 p2_sh = tc_fragLocalPos[2];
        vec3 faceLocal = normalize(cross(p2_sh - p0_sh, p1_sh - p0_sh));
        fragSharpNormal = normalize(faceLocal);
    }

    // Per-vertex tangents are no longer propagated; fragment will compute T/B/N as needed.
#endif
}