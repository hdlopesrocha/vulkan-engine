#version 450

// Two-sided alpha-cutout leaf card. Colour comes from the sRGB atlas layer,
// normal from the tangent-space atlas layer, and AO/roughness/opacity from the
// packed params layer. The card writes depth and never blends, so it composites
// with terrain exactly like the SDF tree it replaces.
#include "../../ubo/UniformObject.glsl"
#include "../../includes/foliage/LeafAtlas.glsl"
#include "../../includes/botanical/BotanicalLeafOptics.glsl"
#include "../../includes/foliage/Wind.glsl"
#include "../../includes/foliage/FoliageParams.glsl"
#include "../../includes/lighting/SceneLighting.glsl"

layout(location = 0) in vec2 inUV;
layout(location = 1) in vec3 inWorldPos;
layout(location = 2) in vec3 inTangent;
layout(location = 3) in vec3 inBitangent;
layout(location = 4) in vec3 inNormal;
layout(location = 5) in vec3 inTint;
layout(location = 6) flat in uint inCell;

layout(location = 0) out vec4 outColor;

layout(std140, set = 0, binding = 0) uniform SolidParamsBlock {
    UniformObject ubo;
};

#include "../../includes/weather/Foliage.glsl"
#include "../../includes/weather/SkyView.glsl"
layout(std140, set = 0, binding = 6) uniform SkyUBOBlock {
    SkyUniform sky;
};
#include "../../includes/weather/Clouds.glsl"
#include "../../includes/weather/AtmosphereLut.glsl"

layout(set = 1, binding = 0) uniform sampler2DArray colorAtlas;
layout(set = 1, binding = 1) uniform sampler2DArray normalAtlas;
layout(set = 1, binding = 2) uniform sampler2DArray paramsAtlas;

void main() {
    const vec2 uv = foliageCardUV(inUV);
    const vec3 layerUV = vec3(uv, float(inCell));

    const vec4 colorSample = texture(colorAtlas, layerUV);
    const vec4 paramsSample = texture(paramsAtlas, layerUV);
    // The colour map carries the source alpha; params.b is the source opacity.
    // Both are sampled from the same cell layer, so their mip chains cannot
    // bleed into a neighbouring leaf.
    const float alpha = colorSample.a * paramsSample.b;
    // Alpha coverage shrinks in coarse mips (the transparent cell margins
    // average into the leaf). Lower the cutoff at high LOD so distant cards
    // keep their far silhouette instead of disappearing completely; near LODs
    // keep the authored hard cutout. Derivatives are evaluated before the
    // discard so helper invocations stay available at the cutout edge.
    const vec2 texelUV = uv * float(FOLIAGE_ATLAS_CELL_SIZE);
    const vec2 texelDX = dFdx(texelUV);
    const vec2 texelDY = dFdy(texelUV);
    const float lod = clamp(
        0.5 * log2(max(dot(texelDX, texelDX), dot(texelDY, texelDY)) + 1e-8),
        0.0, 9.0);
    const float cutoff = mix(pc.render.x, 0.02, smoothstep(5.0, 9.0, lod));
    const vec2 uvDX = texelDX / float(FOLIAGE_ATLAS_CELL_SIZE);
    const vec2 uvDY = texelDY / float(FOLIAGE_ATLAS_CELL_SIZE);
    if (alpha < cutoff) discard;

    vec3 geometricNormal = foliageSafeNormalize(inNormal, vec3(0.0, 1.0, 0.0));
    vec3 tangent = foliageSafeNormalize(inTangent, vec3(1.0, 0.0, 0.0));
    vec3 bitangent = foliageSafeNormalize(inBitangent, vec3(0.0, 1.0, 0.0));
    if (!gl_FrontFacing) {
        // Mirror the basis for the back face so tangent-space normal mapping
        // lights both sides of the card the same way.
        geometricNormal = -geometricNormal;
        bitangent = -bitangent;
    }

    // Explicit gradients keep the normal fetch stable for fragments that
    // survive the cutout at the leaf edge (no implicit LOD after discard).
    const vec3 sampledNormal =
        textureGrad(normalAtlas, layerUV, uvDX, uvDY).xyz * 2.0 - 1.0;
    const vec3 normal = foliageSafeNormalize(
        tangent * sampledNormal.x + bitangent * sampledNormal.y +
            geometricNormal * sampledNormal.z,
        geometricNormal);

    const vec3 sunDirection =
        foliageSafeNormalize(-ubo.lightDirection, vec3(0.0, 1.0, 0.0));
    const vec3 viewDirection = foliageSafeNormalize(
        ubo.viewPosition - inWorldPos, geometricNormal);
    const vec3 halfDirection =
        foliageSafeNormalize(sunDirection + viewDirection, normal);

    const float ao = clamp(paramsSample.r, 0.0, 1.0);
    const float roughness = clamp(paramsSample.g, 0.04, 1.0);
    const float sunAmount = max(dot(normal, sunDirection), 0.0);
    // Thin leaves transmit light from behind and along the view direction
    // (looking through the card toward the sun); the view-dependent lobe
    // gives backlit leaves a natural glow without changing their opacity.
    const float backLight = max(dot(-normal, sunDirection), 0.0);
    const float leafBacklit = clamp(dot(-normal, sunDirection) * 0.5 + 0.5,
                                    0.0, 1.0);
    const float leafThroughView =
        pow(clamp(dot(-viewDirection, sunDirection), 0.0, 1.0), 3.0);
    // Species-aware thickness attenuation factor from the shared botanical
    // optics helper; preserves the existing fast backlight/through-view lobe.
    const float leafThickness = clamp(0.25 + 0.5 * roughness, 0.1, 1.0);
    const float leafOpticsTransmission =
        botanicalLeafTransmission(leafThickness, 0.45, 0.0, 1.0);
    const float leafTransmission =
        (backLight * 0.16 + leafThroughView * leafBacklit * 0.20) *
        (0.6 + 0.8 * leafOpticsTransmission);

    vec3 tint = max(inTint, vec3(0.0));
    vec3 albedo = max(colorSample.rgb, vec3(0.0)) * tint;
    albedo = applyFoliageTint(albedo, 1.0);

    // Phase 9 environmental lighting: LUT sun extinction, ambient sky tint and
    // the shared cloud-shadow transmittance (cards previously had neither).
    vec3 sunAtmo = atmosphereSunAttenuation(sunDirection, inWorldPos.y);
    vec3 ambientAtmo = atmosphereAmbientTint(sunDirection, inWorldPos.y);
    float foliageCloudShadow = (sky.cloudsEnabled != 0u && sunAmount > 0.01)
        ? cloudShadowAt(inWorldPos) : 0.0;
    vec3 sunColor = ubo.lightColor * sunAtmo * (1.0 - foliageCloudShadow);
    if (dot(ubo.lightColor, ubo.lightColor) < 1e-6) sunColor = vec3(1.0);

    const float hemisphere = 0.5 + 0.5 * normal.y;
    const vec3 ambient =
        mix(vec3(0.18, 0.22, 0.26), vec3(0.48, 0.55, 0.62), hemisphere) *
        ao * ambientAtmo;
    const float specularPower = mix(64.0, 8.0, roughness);
    const float specular =
        pow(max(dot(normal, halfDirection), 0.0), specularPower) *
        (1.0 - roughness) * 0.18 * ao;

    vec3 lit = albedo * (sunColor * (sunAmount + leafTransmission) + ambient) +
               sunColor * specular;
    // Moonlight: same leaf transmission/roughness response as the sun term,
    // driven by the scene's derived lunar direction/radiance.
    if (ubo.moonLight.directionEnabled.w > 0.5) {
        vec3 moonL = -foliageSafeNormalize(ubo.moonLight.directionEnabled.xyz,
                                           vec3(0.0, 1.0, 0.0));
        vec3 moonRad = ubo.moonLight.colorShadow.rgb;
        float moonNdotL = max(dot(normal, moonL), 0.0);
        float moonCloud = (ubo.moonLight.colorShadow.w > 0.5 &&
                           sky.cloudsEnabled != 0u && moonNdotL > 0.01)
            ? (1.0 - cloudSunTransmittance(inWorldPos, moonL)) : 0.0;
        moonRad *= (1.0 - moonCloud);
        float moonBack = max(dot(-normal, moonL), 0.0);
        float moonBacklit = clamp(dot(-normal, moonL) * 0.5 + 0.5, 0.0, 1.0);
        float moonThrough = pow(clamp(dot(-viewDirection, moonL), 0.0, 1.0), 3.0);
        float moonTrans = moonBack * 0.16 + moonThrough * moonBacklit * 0.20;
        vec3 moonH = foliageSafeNormalize(moonL + viewDirection, normal);
        float moonSpec = pow(max(dot(normal, moonH), 0.0), specularPower) *
                         (1.0 - roughness) * 0.18 * ao;
        lit += albedo * moonRad * (moonNdotL + moonTrans) + moonRad * moonSpec;
    }

    // Point lights (scene-owned lights plus the optional tree emitter). Cards
    // are unshadowed: no shadow tracing, range cutoff then inverse-power
    // attenuation. The back-lit transmission lobe matches the sun's.
    for (uint i = 0u; i < ubo.lightCounts.y; ++i) {
        PointLightData light = ubo.pointLights[i];
        vec3 delta = light.positionRange.xyz - inWorldPos;
        float d2 = dot(delta, delta);
        if (d2 < 1.0e-8) continue;
        float dist = sqrt(d2);
        float range = light.positionRange.w;
        if (range > 0.0 && dist > range) continue;
        vec3 L = delta / dist;
        vec3 radiance = light.colorShadow.rgb *
                        sceneLightAttenuation(light.attenuation.xyz, dist);
        float diffuse = max(dot(normal, L), 0.0);
        float back = max(dot(-normal, L), 0.0) * 0.16 +
                     pow(clamp(dot(-viewDirection, L), 0.0, 1.0), 3.0) *
                     clamp(dot(-normal, L) * 0.5 + 0.5, 0.0, 1.0) * 0.20;
        float pointSpecular = 0.0;
        if (diffuse > 0.0) {
            vec3 hL = foliageSafeNormalize(L + viewDirection, normal);
            pointSpecular = pow(max(dot(normal, hL), 0.0), specularPower) *
                            (1.0 - roughness) * 0.18 * ao;
        }
        lit += albedo * radiance * (diffuse + back) +
               radiance * pointSpecular;
    }

    // Cutout only: the solid target is single-sample, so alpha-to-coverage is
    // not available; alpha stays 1 for the opaque composite.
    outColor = vec4(lit, 1.0);
}
