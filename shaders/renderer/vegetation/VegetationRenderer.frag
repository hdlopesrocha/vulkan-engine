#version 450

#include "../../includes/Locations.glsl"

// Bladed grass color: procedural root->tip gradient + per-variant palette,
// ambient + Lambert + Blinn-Phong + cloud shadows. (Terrain sun shadows are
// SDF-raymarched; vegetation is not part of that octree representation.)
// Opaque triangles: no alpha discard (depth prepass writes every blade pixel).

layout(location = VARY_UV) in vec3 inTexCoord;  // x=side, y=heightT, z=variant
layout(location = VARY_BRUSHPATCH) in flat int inBrushIndex;
layout(location = VARY_POSWORLD) in      vec3 inWorldPos;
layout(location = VARY_PLANE_NORMAL) in flat vec3 inPlaneNormal;
layout(location = VARY_POSLIGHT) in flat vec3 inTangentWS;
layout(location = VARY_TANGENTWS) in flat vec3 inLightDirN;
layout(location = VARY_VEG_MATERIAL) in flat int inTerrainMaterial;
layout(location = FRAG_OUT_COLOR) out vec4 outColor;

#include "../../includes/SceneBindings.glsl"
#include "../../includes/DebugModes.glsl"
#include "../../includes/weather/SkyView.glsl"
#include "../../includes/noise/Perlin.glsl"
#include "../../includes/weather/Clouds.glsl"
#include "../../includes/vegetation/BladeGrass.glsl"
#include "../../includes/Textures.glsl"
#include "../../includes/solid/MaterialMixCore.glsl"

// Legacy billboard texture set (set=1) is retained in the pipeline layout for
// compatibility but intentionally undeclared here: bladed grass is fully
// procedural. The terrain albedo array (set 0) is sampled only for the
// texture-driven colour match below.
const float kTerrainColourInfluence = 0.65;

layout(set = 2, binding = 0) uniform WindParamsUBO {
    vec4 windDirAndStrength;
    vec4 windNoise;
    vec4 windShape;
    vec4 windTurbulence;
    vec4 densityParams;
    vec4 cameraPosAndFalloff;
} windParams;


layout(push_constant) uniform PushConstants {
    float billboardScale;
    float windEnabled;
    float windTime;
    float impostorDistance;
};

#include "../../includes/vegetation/GrassShading.glsl"

void main() {
    // Debug: raw LOD source, no shading. Red = bladed grass (this shader),
    // blue = impostor (impostors.frag). The color edge is the hand-off.
    if (ubo.debugMode == DEBUG_MODE_VEGETATION_LOD) {
        outColor = vec4(1.0, 0.0, 0.0, 1.0);
        return;
    }

    bool shadowPass = windEnabled < 0.0;

    float heightT = clamp(inTexCoord.y, 0.0, 1.0);
    float side = inTexCoord.x;
    int variant = inBrushIndex;

    vec3 rootColor, tipColor;
    bladePalette(variant, rootColor, tipColor);

    // Per-tuft variation (shared formula with the impostor path, which
    // evaluates it at the depth-reconstructed blade pos).
    float varMix = grassVariation(inWorldPos);
    rootColor *= (1.0 + varMix);
    tipColor *= (1.0 + varMix);

    // Root->tip gradient with a slight edge darken across the blade width
    // (fake fold shading: center brighter, edges darker).
    vec3 albedo = mix(rootColor, tipColor, pow(heightT, 1.25));
    albedo *= 1.0 - 0.18 * clamp(abs(side), 0.0, 1.0);

    // Texture-driven colour: adopt the hue of the assigned terrain material's
    // albedo at this spot. The divisor preserves the terrain texel's
    // luminance, so a dry/yellow grass layer yields dry/yellow blades while a
    // dark green layer yields dark blades. No global green tint is applied.
    if (brushIsValid(inTerrainMaterial)) {
        const int terrainLayer = brushLayer(inTerrainMaterial);
        vec3 terrainColour = texture(albedoArray,
            vec3(inWorldPos.xz * 0.20, float(terrainLayer))).rgb;
        float terrainLuma = max(dot(terrainColour, vec3(0.299, 0.587, 0.114)), 0.06);
        vec3 hue = clamp(terrainColour / terrainLuma, vec3(0.0), vec3(2.0));
        // The owning Material Group's authored vegetation tint keeps grass
        // families visually distinct (e.g. dry meadow vs. dark forest floor).
        int group = mixPrimaryGroup(inTerrainMaterial);
        vec3 groupTint = (group >= 0) ? materialGroups[group].vegetationTint.rgb
                                      : vec3(1.0);
        albedo *= mix(vec3(1.0), hue * groupTint, kTerrainColourInfluence);
    }

    // Blade world normal: face normal flipped for back-faces (two-sided).
    vec3 faceN = gl_FrontFacing ? normalize(inPlaneNormal) : -normalize(inPlaneNormal);

    // Canonical debug views 1/2/3 (see DebugModes.glsl): shading normal is
    // the two-sided normal above, geometric is the raw blade-plane normal,
    // face is the rasterizer facet from screen-space derivatives.
    if (ubo.debugMode == DEBUG_MODE_SHADING_NORMAL) {
        outColor = vec4(normalize(faceN) * 0.5 + 0.5, 1.0);
        return;
    }
    if (ubo.debugMode == DEBUG_MODE_GEOMETRIC_NORMAL) {
        outColor = vec4(normalize(inPlaneNormal) * 0.5 + 0.5, 1.0);
        return;
    }
    if (ubo.debugMode == DEBUG_MODE_FACE_NORMAL) {
        vec3 fn = normalize(cross(dFdy(inWorldPos), dFdx(inWorldPos)));
        outColor = vec4(fn * 0.5 + 0.5, 1.0);
        return;
    }

    outColor = vec4(grassShade(albedo, faceN, inLightDirN, inWorldPos, shadowPass), 1.0);
}
