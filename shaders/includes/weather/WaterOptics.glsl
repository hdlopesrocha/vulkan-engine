#ifndef WATER_OPTICS_GLSL
#define WATER_OPTICS_GLSL

// ── Water optics, colour, Fresnel/roughness, caustics and glitter ─────────
// Pure analytic helpers shared by the raymarched water column, the surface
// composition hooks and foam/lighting. Requires WaterParamsNamed.glsl.
#include "../../types/WaterParamsNamed.glsl"
#include "../noise/Perlin2D.glsl"

// Effective per-metre extinction: legacy Beer-Lambert absorption + turbidity
// and suspended-particle attenuation. Turbid/sediment water absorbs the
// shorter (red/green) wavelengths faster and shifts toward turbidityColor.
vec3 waterEffectiveExtinction(WaterParamsNamed wp) {
    vec3 base = max(wp.absorption, vec3(0.0)) *
                max(wp.absorptionScale, 0.0);
    float turb = clamp(wp.turbidity + wp.flowSediment * 0.5, 0.0, 1.0);
    float susp = max(wp.suspendedParticleDensity, 0.0);
    vec3 sed = max(wp.turbidityColor, vec3(0.0));
    vec3 particle = sed * (0.25 * turb + 0.12 * susp) +
                    vec3(0.22, 0.42, 0.62) * (0.18 * turb);
    return base * (1.0 + 0.55 * turb) + particle;
}

float waterColumnDepthFade(WaterParamsNamed wp, float thickness) {
    float t = max(thickness, 0.0);
    float fade = 1.0 - exp(-t * max(wp.depthFalloff, 1.0e-4));
    if (wp.tintShoreFadeDepth > 0.001 && t > 1.0e-4)
        fade *= smoothstep(0.0, max(wp.tintShoreFadeDepth, 1.0e-4), t);
    return clamp(fade, 0.0, 1.0);
}

// Beer-Lambert transmittance of one water column plus an optional visibility
// limit (underwaterVisibility > 0). Clamped for numerical safety.
vec3 waterColumnTransmittance(WaterParamsNamed wp, float thickness) {
    float t = max(thickness, 0.0);
    vec3 optical = min(waterEffectiveExtinction(wp) * t, vec3(5.0));
    vec3 trans = exp(-optical);
    if (wp.underwaterVisibility > 0.01) {
        float vis = exp(-t / max(wp.underwaterVisibility, 0.05));
        trans *= vis;
    }
    return trans;
}

// Apply the water column to a refracted bed radiance. Depth-dependent
// shallow->deep colour, turbidity/sediment scatter, absorption, scattering
// colour and transparency are combined; manual waterColor/waterTint remain
// authoritative when the new fields are zero (legacy parity).
vec3 waterColumnShade(WaterParamsNamed wp, vec3 bedColor, float thickness,
                      float tintShoreFade) {
    float t = max(thickness, 0.0);
    vec3 trans = waterColumnTransmittance(wp, t);
    float fade = waterColumnDepthFade(wp, t);
    if (tintShoreFade > 0.001 && t > 1.0e-4)
        fade *= smoothstep(0.0, max(tintShoreFade, 1.0e-4), t);

    vec3 deep = max(wp.waterColor, vec3(0.0));
    vec3 shallow = max(wp.shallowColor, vec3(0.0));
    vec3 scatter = max(wp.scatteringColor, vec3(0.0)) *
                   max(wp.scatteringScale, 0.0);
    float turb = clamp(wp.turbidity + wp.flowSediment * 0.5, 0.0, 1.0);
    vec3 sediment = mix(deep, max(wp.turbidityColor, vec3(0.0)),
                        clamp(turb * 0.65, 0.0, 1.0));

    // Legacy parity: shallowColorDepth == 0 keeps the single authored
    // waterColor tint (shallowColor may be stale on old saved scenes).
    vec3 columnTint = deep;
    if (wp.shallowColorDepth > 0.01) {
        float shallowMix = 1.0 - clamp(1.0 - exp(-t / max(wp.shallowColorDepth, 0.01)), 0.0, 1.0);
        columnTint = mix(deep, shallow, shallowMix * 0.85);
    }
    float sedMix = clamp(turb * 0.55, 0.0, 0.85);
    columnTint = mix(columnTint, sediment, sedMix);

    float tintBlend = clamp(fade * wp.waterTint, 0.0,
                            clamp(1.0 - wp.transparency, 0.0, 1.0));
    // Suspended/turbid water scatters more and hides the bed even when the
    // legacy transparency is high. Zero turbidity/particles keep legacy parity.
    float suspended = max(turb, wp.suspendedParticleDensity * 0.25);
    if (suspended > 0.001) {
        float turbBlend = (1.0 - exp(-t * (0.08 + 0.5 * turb +
                                           0.08 * wp.suspendedParticleDensity))) *
                          clamp(0.25 + 0.5 * turb, 0.0, 0.75);
        tintBlend = clamp(max(tintBlend, turbBlend), 0.0, 1.0);
    }
    vec3 bedAttenuated = max(bedColor, vec3(0.0)) * trans;
    vec3 body = columnTint;
    if (suspended > 0.001)
        body += scatter * 0.35 * (0.2 + 0.8 * turb);
    return mix(bedAttenuated, body, tintBlend);
}

// Fresnel reflectance with configurable F0. The profile's fresnelPower still
// shapes the angular falloff, and surface roughness/distance conservatively
// raises low-angle reflectance (energy-preserving clamp).
float waterFresnelReflectance(WaterParamsNamed wp, vec3 N, vec3 V,
                              float roughness, float distance) {
    float ndv = clamp(dot(normalize(N), normalize(V)), 0.0, 1.0);
    float power = clamp(mix(wp.fresnelPower, 1.0, 0.25), 1.0, 8.0);
    float f0 = clamp(wp.fresnelF0 > 0.0 ? wp.fresnelF0 : 0.02, 0.0, 0.25);
    float schlick = f0 + (1.0 - f0) * pow(1.0 - ndv, power);
    float rough = clamp(roughness + smoothstep(wp.waveLodDistance,
                                               max(wp.waveLodFade, wp.waveLodDistance + 1.0),
                                               distance) * 0.08,
                        0.0, 0.35);
    return clamp(schlick + rough * ndv * 0.15, 0.0, 1.0);
}

// Composed mirror weight matching the legacy raster expression while using
// the richer Fresnel/roughness path. uniformReflection drops Fresnel.
float waterReflectionMix(WaterParamsNamed wp, vec3 N, vec3 V, float roughness,
                         float distance) {
    if (!wp.enableReflection) return 0.0;
    float fresnel = waterFresnelReflectance(wp, N, V, roughness, distance);
    float reflMix = wp.uniformReflection
        ? clamp(wp.reflectionStrength, 0.0, 1.0)
        : mix(fresnel, 1.0, clamp(wp.reflectionStrength, 0.0, 1.0));
    return clamp(reflMix, 0.0, 1.0);
}

// Reflection roughness: profile roughness, surface roughness and wind
// influence, plus distance LOD to keep distant mirror reflections stable.
float waterReflectionRoughness(WaterParamsNamed wp, float distance,
                               float windSpeed) {
    float wind = clamp(windSpeed / max(wp.windWaveReference, 0.5), 0.0, 2.0);
    float base = max(wp.reflectionRoughness, 0.0) +
                 max(wp.surfaceRoughness, 0.0) * 0.35;
    base *= 1.0 + 0.35 * wind * max(wp.windRoughnessResponse, 0.0);
    float lod = smoothstep(wp.waveLodDistance,
                           max(wp.waveLodFade, wp.waveLodDistance + 1.0),
                           distance) * 0.16;
    return clamp(base + lod, 0.0, 0.40);
}

float waterRefractionRoughness(WaterParamsNamed wp, float distance) {
    float lod = smoothstep(wp.waveLodDistance,
                           max(wp.waveLodFade, wp.waveLodDistance + 1.0),
                           distance) * 0.10;
    return clamp(wp.refractionRoughness + wp.surfaceRoughness * 0.2 + lod,
                 0.0, 0.35);
}

// Deterministic micro-normal perturbation for rough reflection/refraction.
vec3 waterRoughNormal(vec3 N, vec3 p, float time, float roughness) {
    if (roughness <= 1.0e-4) return N;
    vec3 up = abs(N.y) < 0.999 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 T = normalize(cross(up, N));
    vec3 B = cross(N, T);
    float s = 1.7;
    vec2 q = p.xz * s + vec2(time * 0.37, -time * 0.29);
    float n1 = perlin2(q);
    float n2 = perlin2(q * 2.31 + vec2(19.3, 7.1));
    float n3 = perlin2(q * 4.67 - vec2(time * 0.41, 3.7));
    vec2 grad = vec2(n1 + 0.5 * n2, n2 - 0.5 * n3) * roughness * 0.65;
    vec3 n = normalize(N - grad.x * T - grad.y * B);
    return (dot(n, n) > 0.25) ? n : N;
}

// Physically motivated caustic focusing from the wave height field curvature.
// The surface wave phase spectrum supplies the focusing curvature; the bottom
// irradiance is the inverse Jacobian of the refracted ray map approximated by
// 1/|1 + d*K*d2h/du2| (softness clamps the fold). Returns focused excess
// irradiance (>=0) driven by the shared clock and measured column depth.
float waterCausticFocus(WaterParamsNamed wp, vec3 p, float time, float depth) {
    if (wp.causticIntensity <= 0.0 || depth <= 0.0) return 0.0;
    float t = time * max(wp.causticSpeed, 0.0);
    float d = depth * max(wp.causticDepthScale, 0.0);
    float laplacian = 0.0;
    int bands = clamp(wp.waveComponentCount, 1, 4);
    vec2 baseDir = normalize(wp.waveDirection + vec2(1.0e-5, 0.0));
    for (int i = 0; i < 4; ++i) {
        if (i >= bands) break;
        float lambda = max(wp.waveBandWavelength[i], 0.1);
        float k = 6.28318530718 / lambda;
        float omega = k * max(wp.waveBandSpeed[i], 0.2);
        float c = cos(wp.waveBandDirectionOffset[i]);
        float s = sin(wp.waveBandDirectionOffset[i]);
        vec2 dir = vec2(c * baseDir.x - s * baseDir.y,
                        s * baseDir.x + c * baseDir.y);
        float phase = k * dot(p.xz, dir) - omega * t +
                      wp.waveBandPhase[i] + float(i) * 1.3;
        float amp = wp.waveBandAmplitude[i] * wp.waveAmplitudeMeters;
        // Second derivative along propagation: -A k^2 sin(phase).
        laplacian += amp * k * k * sin(phase) * clamp(wp.waveBandWeight[i], 0.0, 1.5);
    }
    // Snell focusing factor K ~ 1/(n * cos^3 theta_t); use a moderate
    // representative factor (sun near overhead) clamped to robust values.
    float K = 0.55;
    float jac = 1.0 + clamp(d * K * laplacian, -0.85, 12.0);
    float soft = clamp(wp.causticSoftness, 0.02, 1.0);
    float gain = 1.0 / max(abs(jac), soft);
    return clamp(gain - 1.0, 0.0, 4.0) * clamp(abs(jac), 0.0, 1.0);
}

vec3 waterCausticIrradiance(WaterParamsNamed wp, vec3 p, float time,
                            float depth, vec3 sunColor) {
    float focus = waterCausticFocus(wp, p, time, depth);
    if (focus <= 0.0) return vec3(0.0);
    vec3 trans = waterColumnTransmittance(wp, depth * 0.5);
    return max(wp.causticColor, vec3(0.0)) * max(wp.causticIntensity, 0.0) *
           focus * trans * max(sunColor, vec3(0.0));
}

// Sun glitter: deterministic micro-facet sparkle cells modulated by the wave
// normal and view/sun geometry. Uses the shared clock (no independent time).
vec3 waterGlitterSpecular(WaterParamsNamed wp, vec3 Nw, vec3 V, vec3 toSun,
                          vec3 p, float time, vec3 sunColor, float detail) {
    float intensity = max(wp.glitterIntensity, 0.0);
    if (intensity <= 0.0 || detail <= 0.0) return vec3(0.0);
    vec3 H = normalize(toSun + normalize(V));
    float ndh = max(dot(Nw, H), 0.0);
    float sharp = max(wp.specularPower, 2.0);
    float core = pow(ndh, sharp * 0.5);
    vec2 q = p.xz * 0.9 + vec2(time * 0.23, -time * 0.19);
    vec2 cell = floor(q);
    vec2 f = fract(q) - 0.5;
    float h1 = fract(sin(dot(cell, vec2(127.1, 311.7))) * 43758.5453);
    float h2 = fract(sin(dot(cell + 13.7, vec2(269.5, 183.3))) * 28001.8384);
    float sparkle = smoothstep(0.22, 0.02, length(f - 0.5 * vec2(sin(h1 * 6.28 + time),
                                                                  cos(h2 * 6.28 - time))));
    sparkle *= 0.55 + 0.45 * sin(time * (2.0 + h1 * 3.0) + h2 * 6.28);
    return max(sunColor, vec3(0.0)) * intensity * sparkle * core * detail;
}

#endif // WATER_OPTICS_GLSL
