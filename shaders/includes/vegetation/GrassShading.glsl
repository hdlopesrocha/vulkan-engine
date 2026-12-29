// Unified grass shading shared by VegetationRenderer.frag (blades) and
// VegetationRendererImpostor.frag (captured tufts), so the LOD hand-off has
// no brightness edge. Requires before inclusion: SceneBindings.glsl (ubo),
// src/world/weather/SkyView.glsl (sky) and src/world/weather/Clouds.glsl (cloudShadowAt). Callers
// supply the albedo, the two-sided
// world normal, the (flat, pre-normalized) light direction, the true surface
// world position and the shadowPass gate.
#ifndef GRASS_SHADING_GLSL
#define GRASS_SHADING_GLSL

const float kGrassAmbient  = 0.32;
const float kGrassSpecular = 0.06;
const float kGrassShine    = 24.0;
// Backlit translucency gain. Deliberately height-independent so blades and
// impostors (which have no heightT) evaluate bit-identical values.
const float kGrassTransl   = 0.25;

// Shortest-arc tilt helper shared with the impostor depth/shadow shaders
// (moved to NormalTilt.glsl so texture-free fragment shaders can include it
// without pulling in perlin/windParams).
#include "NormalTilt.glsl"
#include "../weather/Foliage.glsl"
#include "../weather/Lightning.glsl"
#include "../weather/AtmosphereLut.glsl"

// Per-tuft albedo variation. Blades call it with the fragment world pos,
// impostors with the depth-reconstructed blade pos: same 3 m cells, same
// single factor applied to root and tip, so both LODs agree exactly.
float grassVariation(vec3 worldPos) {
    float varHash = fract(sin(dot(floor(worldPos.xz * 3.0), vec2(127.1, 311.7))) * 43758.5453);
    return (varHash - 0.5) * 0.22;
}

// Ambient + Lambert + Blinn-Phong + backlit translucency, gated by cloud
// shadows. Rasterized vegetation is not part of the octree SDF representation,
// so it cannot evaluate the SDF shadow ray without inventing a different LOD;
// direct sun visibility on terrain is evaluated by the octree raymarcher.
vec3 grassShade(vec3 albedo, vec3 N, vec3 L, vec3 worldPos, bool shadowPass) {
    // Grass blades/impostors are all foliage: apply the seasonal tint before
    // lighting so the root->tip gradient keeps its shape.
    albedo = applyFoliageTint(albedo, 1.0);
    float NdotL = max(dot(N, L), 0.0);
    vec3 V = normalize(ubo.viewPosition - worldPos);
    vec3 H = normalize(L + V);
    float NdotH = (NdotL > 0.0) ? max(dot(N, H), 0.0) : 0.0;
    // Thin-blade transmission: light from behind the surface plus a
    // view-dependent lobe strongest when the camera looks through the blade
    // toward the sun. Both blades and impostors share this exact expression,
    // so the LOD hand-off remains bit-consistent.
    float backlit = clamp(dot(-N, L) * 0.5 + 0.5, 0.0, 1.0);
    float throughView = pow(clamp(dot(-V, L), 0.0, 1.0), 3.0);
    float transl = (pow(backlit, 2.0) * 0.65 +
                    pow(backlit, 1.5) * throughView * 0.55) * kGrassTransl;
    // Phase 9 environmental lighting: same LUT sun extinction and ambient sky
    // tint as solid/water so the vegetation hand-off stays consistent.
    vec3 sunAtmo = atmosphereSunAttenuation(L, worldPos.y);
    vec3 ambientAtmo = atmosphereAmbientTint(L, worldPos.y);
    vec3 sunRadiance = ubo.lightColor * sunAtmo;
    vec3 ambient  = kGrassAmbient            * ubo.lightColor * ambientAtmo;
    vec3 diffuse  = NdotL                    * sunRadiance;
    vec3 specular = pow(NdotH, kGrassShine) * kGrassSpecular * sunRadiance;
    float shadow = 0.0;
    if (!shadowPass && (sky.cloudsEnabled != 0u) && NdotL > 0.01) {
        float cloudShadow = cloudShadowAt(worldPos);
        shadow = 1.0 - (1.0 - shadow) * (1.0 - cloudShadow);
    }
    vec3 lighting = ambient + (diffuse + specular) * (1.0 - shadow);
    vec3 result = albedo * lighting +
                  albedo * transl * sunRadiance * (1.0 - shadow);
    // Physical Moonlight: independent directional contribution using the same
    // two-sided thin-blade response and cloud transmittance. Zero when disabled,
    // below the horizon, New Moon or occluded by a cloud.
    if (ubo.moonLight.directionEnabled.w > 0.5) {
        vec3 moonL = -normalize(ubo.moonLight.directionEnabled.xyz);
        vec3 moonRad = ubo.moonLight.colorShadow.rgb;
        float moonNdotL = max(dot(N, moonL), 0.0);
        vec3 moonH = normalize(moonL + V);
        float moonNdotH = (moonNdotL > 0.0) ? max(dot(N, moonH), 0.0) : 0.0;
        float moonBacklit = clamp(dot(-N, moonL) * 0.5 + 0.5, 0.0, 1.0);
        float moonThrough = pow(clamp(dot(-V, moonL), 0.0, 1.0), 3.0);
        float moonTransl = (pow(moonBacklit, 2.0) * 0.65 +
                            pow(moonBacklit, 1.5) * moonThrough * 0.55) * kGrassTransl;
        float moonShadow = 0.0;
        if (!shadowPass && ubo.moonLight.colorShadow.w > 0.5 && (sky.cloudsEnabled != 0u) && moonNdotL > 0.01) {
            moonShadow = 1.0 - cloudSunTransmittance(worldPos, moonL);
        }
        float moonLit = 1.0 - moonShadow;
        vec3 moonVisRad = moonRad * moonLit;
        result += albedo * moonVisRad * (moonNdotL + moonTransl);
        result += moonVisRad * pow(moonNdotH, kGrassShine) * kGrassSpecular;
    }
    // Lightning flash (zero cost when no strike is active).
    result += lightningSurfaceLighting(N, V, albedo, kGrassShine);
    return result;
}

#endif // GRASS_SHADING_GLSL
