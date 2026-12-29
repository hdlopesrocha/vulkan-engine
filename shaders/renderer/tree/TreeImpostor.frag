#version 450

#include "../../ubo/UniformObject.glsl"

layout(location = 0) in vec2 inUV0;
layout(location = 1) in vec2 inUV1;
layout(location = 2) in vec2 inUV2;
layout(location = 3) in vec2 inUV3;
layout(location = 4) in vec4 inWeights;
layout(location = 5) in vec3 inTint;
layout(location = 6) in vec3 inWorldPos;
layout(location = 7) flat in vec2 inYawCosSin;

layout(location = 0) out vec4 outColor;

layout(std140, set = 0, binding = 0) uniform SolidParamsBlock {
    UniformObject ubo;
};

#include "../../includes/DebugModes.glsl"
#include "../../includes/weather/Foliage.glsl"
#include "../../includes/weather/SkyView.glsl"
layout(std140, set = 0, binding = 6) uniform SkyUBOBlock {
    SkyUniform sky;
};
#include "../../includes/weather/Clouds.glsl"
#include "../../includes/weather/AtmosphereLut.glsl"
#include "../../includes/lighting/SceneLighting.glsl"

// Colour atlas: linear albedo premultiplied by coverage (RGB) + coverage (A).
layout(set = 1, binding = 0) uniform sampler2D impostorAtlas;
// Shading atlas (half resolution, sampled at LOD 0): RG = octahedral
// tree-space normal, B = foliage mask, A = baked canopy AO.
layout(set = 1, binding = 1) uniform sampler2D impostorShading;

// The solid pass is single-sampled, so alpha-to-coverage is unavailable.
// This ordered-dither threshold is the A2C approximation: coverage keeps the
// pipeline opaque with depth writes, while partially covered leaf edges
// dissipate stochastically instead of ending in a hard staircase.
float bayer4(ivec2 p) {
    const float kernel[16] = float[16](
         0.0,  8.0,  2.0, 10.0,
        12.0,  4.0, 14.0,  6.0,
         3.0, 11.0,  1.0,  9.0,
        15.0,  7.0, 13.0,  5.0);
    return (kernel[(p.y & 3) * 4 + (p.x & 3)] + 0.5) / 16.0;
}

vec3 impostorSafeNormalize(vec3 value, vec3 fallback) {
    float len2 = dot(value, value);
    return len2 > 1e-12 ? value * inversesqrt(len2) : fallback;
}

vec3 octahedralDecode(vec2 encoded) {
    vec2 e = encoded * 2.0 - 1.0;
    vec3 n = vec3(e, 1.0 - abs(e.x) - abs(e.y));
    if (n.z < 0.0) {
        n.xy = (1.0 - abs(n.yx)) *
               vec2(n.x >= 0.0 ? 1.0 : -1.0, n.y >= 0.0 ? 1.0 : -1.0);
    }
    return normalize(n);
}

void main() {
    vec4 s0 = texture(impostorAtlas, inUV0);
    vec4 s1 = texture(impostorAtlas, inUV1);
    vec4 s2 = texture(impostorAtlas, inUV2);
    vec4 s3 = texture(impostorAtlas, inUV3);

    // Premultiplied cross-fade: the atlas RGB is already coverage weighted,
    // so transparent texels of one view cannot darken a neighbouring view.
    vec4 accum = s0 * inWeights.x + s1 * inWeights.y +
                 s2 * inWeights.z + s3 * inWeights.w;
    float alpha = accum.a;
    vec3 albedo = accum.rgb / max(alpha, 1e-4);

    // Per-view shading inputs. Explicit LOD 0: the normal atlas has no mips
    // (mip averaging would cancel opposite-facing normals across view cells).
    vec4 n0 = textureLod(impostorShading, inUV0, 0.0);
    vec4 n1 = textureLod(impostorShading, inUV1, 0.0);
    vec4 n2 = textureLod(impostorShading, inUV2, 0.0);
    vec4 n3 = textureLod(impostorShading, inUV3, 0.0);

    vec3 localN = impostorSafeNormalize(
        octahedralDecode(n0.rg) * inWeights.x +
            octahedralDecode(n1.rg) * inWeights.y +
            octahedralDecode(n2.rg) * inWeights.z +
            octahedralDecode(n3.rg) * inWeights.w,
        vec3(0.0, 1.0, 0.0));
    float foliageMask = dot(vec4(n0.b, n1.b, n2.b, n3.b), inWeights);
    float ao = dot(vec4(n0.a, n1.a, n2.a, n3.a), inWeights);

    // Soft coverage threshold with a screen-space dither, used for leaf
    // canopies. Solid texels (foliageMask = 0: bark, statue concrete, bridge
    // steel) are thin in the square fit box and their coverage falls below the
    // canopy threshold at distance, so they get a hard alpha test instead.
    float coverage = smoothstep(0.26, 0.58, alpha);
    coverage = mix(step(0.00005, alpha), coverage, foliageMask);
    if (coverage <= bayer4(ivec2(gl_FragCoord.xy))) discard;

    // The atlas normal is in the tree's canonical frame. Rotate it into world
    // space with the same R_y(yaw) the SDF stamp used (Transformation).
    float cy = inYawCosSin.x;
    float sy = inYawCosSin.y;
    vec3 N = vec3(cy * localN.x + sy * localN.z,
                  localN.y,
                  -sy * localN.x + cy * localN.z);

    // The billboard shows the visible half of the canopy; flip the captured
    // normal to the viewer hemisphere like the two-sided leaf-card path.
    vec3 V = normalize(ubo.viewPosition - inWorldPos);
    if (dot(N, V) < 0.0) N = -N;

    vec3 color = albedo * inTint;
    color = applyFoliageTint(color, foliageMask);

    if (ubo.debugMode == DEBUG_MODE_ALBEDO) {
        outColor = vec4(color, 1.0);
        return;
    }
    if (ubo.debugMode == DEBUG_MODE_SHADING_NORMAL) {
        outColor = vec4(N * 0.5 + 0.5, 1.0);
        return;
    }

    // Same sun/ambient/back-light/specular model as Foliage.frag so the
    // impostor and the near leaf cards hand off without a brightness edge.
    vec3 sunDirection = impostorSafeNormalize(
        -ubo.lightDirection, vec3(0.0, 1.0, 0.0));
    vec3 sunAtmo = atmosphereSunAttenuation(sunDirection, inWorldPos.y);
    vec3 ambientAtmo = atmosphereAmbientTint(sunDirection, inWorldPos.y);
    float NdotL = max(dot(N, sunDirection), 0.0);
    float impostorCloudShadow = (sky.cloudsEnabled != 0u && NdotL > 0.01)
        ? cloudShadowAt(inWorldPos) : 0.0;
    vec3 sunColor = ubo.lightColor * sunAtmo * (1.0 - impostorCloudShadow);
    if (dot(ubo.lightColor, ubo.lightColor) < 1e-6) sunColor = vec3(1.0);
    // Thin leaves transmit a little light; trunks do not.
    float backLight = max(dot(-N, sunDirection), 0.0) * foliageMask;
    float hemisphere = 0.5 + 0.5 * N.y;
    vec3 leafAmbient = mix(vec3(0.18, 0.22, 0.26),
                           vec3(0.48, 0.55, 0.62), hemisphere) * ao;
    // Trunks keep the solid-surface ambient factor (0.4) so bark stays darker
    // than the leaf canopy, matching the raymarched branches.
    vec3 ambient = color * mix(vec3(0.40 * ao), leafAmbient, foliageMask) *
                   ambientAtmo;

    float roughness = mix(0.90, 0.60, foliageMask);
    vec3 halfDirection = impostorSafeNormalize(sunDirection + V, N);
    float specular = pow(max(dot(N, halfDirection), 0.0),
                         mix(64.0, 8.0, roughness)) *
                     (1.0 - roughness) * 0.18 * ao;

    vec3 lit = color * sunColor * (NdotL + backLight * 0.22) + ambient +
               sunColor * specular;
    // Moonlight shares the same bark/leaf response (trunks do not transmit).
    if (ubo.moonLight.directionEnabled.w > 0.5) {
        vec3 moonL = impostorSafeNormalize(-ubo.moonLight.directionEnabled.xyz,
                                           vec3(0.0, 1.0, 0.0));
        vec3 moonRad = ubo.moonLight.colorShadow.rgb;
        float moonNdotL = max(dot(N, moonL), 0.0);
        float moonCloud = (ubo.moonLight.colorShadow.w > 0.5 &&
                           sky.cloudsEnabled != 0u && moonNdotL > 0.01)
            ? (1.0 - cloudSunTransmittance(inWorldPos, moonL)) : 0.0;
        moonRad *= (1.0 - moonCloud);
        float moonBack = max(dot(-N, moonL), 0.0) * foliageMask;
        vec3 moonH = impostorSafeNormalize(moonL + V, N);
        float moonSpec = pow(max(dot(N, moonH), 0.0),
                             mix(64.0, 8.0, roughness)) *
                         (1.0 - roughness) * 0.18 * ao;
        lit += color * moonRad * (moonNdotL + moonBack * 0.22) +
               moonRad * moonSpec;
    }

    // Point lights (scene-owned lights plus the optional tree emitter).
    // Impostors are unshadowed: range cutoff then inverse-power attenuation.
    // Back-lit transmission is gated by foliageMask so trunks do not
    // transmit, and specular uses the same roughness/coefficient pair as the
    // sun term.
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
        float diffuse = max(dot(N, L), 0.0);
        float back = max(dot(-N, L), 0.0) * foliageMask * 0.22;
        float pointSpecular = 0.0;
        if (diffuse > 0.0) {
            vec3 hL = impostorSafeNormalize(L + V, N);
            pointSpecular = pow(max(dot(N, hL), 0.0),
                                mix(64.0, 8.0, roughness)) *
                            (1.0 - roughness) * 0.18 * ao;
        }
        lit += color * radiance * (diffuse + back) +
               radiance * pointSpecular;
    }
    outColor = vec4(lit, 1.0);
}
