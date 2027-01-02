#ifndef EARTH_CLOUDS_GLSL
#define EARTH_CLOUDS_GLSL

// Spherical layered procedural Earth clouds for the planetary globe pass.
// Density is evaluated in planet-fixed spherical coordinates using continuous
// 3D noise on the sphere (no flat plane), advected by a deterministic wind
// rotation and modulated by the live WeatherSystem CloudDynamics snapshot and
// EarthWeatherProfile. Lighting uses atmospheric sun transmittance, bounded
// cloud self-shadowing, Henyey-Greenstein forward scattering and a multiple-
// scattering/ambient approximation. No baked global volume is stored.
//
// Requires: EarthGlobeUniform (shaders/ubo/EarthGlobeUniform.glsl),
// includes/noise/Perlin.glsl and EarthAtmosphere.glsl (for sun transmittance
// and the medium struct). CPU reference: src/world/planetary/EarthCloudModel.

#include "../noise/Perlin.glsl"
#include "EarthAtmosphere.glsl"

// Interval of a ray inside a spherical shell [innerR, outerR]. Handles
// cameras outside, inside the shell, and below the inner sphere; returns the
// first (near-side) shell crossing bounded to positive ray distance.
bool earthCloudShellInterval(vec3 oHi, vec3 oLo, vec3 dir,
                             float innerR, float outerR, float cameraRadius,
                             out float enter, out float exit) {
    enter = 0.0;
    exit = 0.0;
    float f0 = 0.0;
    float f1 = 0.0;
    if (!earthRaySphereDS(oHi, oLo, dir, outerR, f0, f1)) return false;
    if (f1 <= 1.0e-3) return false;
    if (cameraRadius >= outerR - 0.5) {
        enter = max(f0, 0.0);
        exit = f1;
        float n0 = 0.0;
        float n1 = 0.0;
        if (earthRaySphereDS(oHi, oLo, dir, innerR, n0, n1) &&
            n0 > enter && n0 < exit) {
            exit = n0;
        }
    } else if (cameraRadius <= innerR + 0.5) {
        float n0 = 0.0;
        float n1 = 0.0;
        if (!earthRaySphereDS(oHi, oLo, dir, innerR, n0, n1)) return false;
        enter = max(n1, 0.0);
        exit = f1;
    } else {
        enter = 0.0;
        exit = f1;
    }
    return exit > enter + 1.0e-2;
}

float earthCloudSmoothstep(float e0, float e1, float x) {
    if (abs(e1 - e0) < 1.0e-6) return x >= e1 ? 1.0 : 0.0;
    float t = clamp((x - e0) / (e1 - e0), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

float earthCloudVerticalProfile(float h01, float verticalDevelopment) {
    if (h01 < 0.0 || h01 > 1.0) return 0.0;
    float base = earthCloudSmoothstep(0.0, 0.10 + 0.04 * verticalDevelopment, h01);
    float topStart = max(0.35, 0.62 - 0.15 * verticalDevelopment);
    float top = 1.0 - earthCloudSmoothstep(topStart, 1.0, h01);
    float shape = pow(max(1.0 - h01, 0.0),
                      0.55 - 0.20 * verticalDevelopment);
    return clamp(base * top * (0.65 + 0.35 * shape), 0.0, 1.0);
}

float earthCloudFbm(vec3 p, int octaves) {
    float sum = 0.0;
    float amp = 0.5;
    float total = 0.0;
    int count = clamp(octaves, 1, 6);
    vec3 q = p;
    for (int i = 0; i < 6; ++i) {
        if (i >= count) break;
        sum += (0.5 + 0.5 * perlinNoise3D(q)) * amp;
        total += amp;
        amp *= 0.5;
        q = q * 2.03 + vec3(17.1, -9.7, 5.3);
    }
    return total > 0.0 ? sum / total : 0.0;
}

float earthCloudWeatherMod(vec3 dir, EarthGlobeUniform eg) {
    float mod = 1.0 + 0.25 * max(eg.earthCloudWeather.x, 0.0);
    if (eg.cloudDynamicsA.x < 0.5) return mod;
    float humidity = clamp(eg.cloudDynamicsA.z, 0.0, 1.0);
    float development = clamp(eg.cloudDynamicsC.x, 0.0, 1.0);
    float storm = clamp(eg.cloudDynamicsC.z, 0.0, 1.0);
    mod *= 0.78 + 0.34 * humidity + 0.30 * development + 0.25 * storm;
    float Rkm = max(eg.atmosphereShape.x * 0.001, 1.0);
    float lon = atan(dir.z, dir.x);
    float lat = asin(clamp(dir.y, -1.0, 1.0));
    float cosLat = max(cos(lat), 0.05);
    float radiusKm = max(eg.cloudDynamicsF.w, 1.0);
    if (storm > 0.0 && eg.cloudDynamicsF.z > 0.0) {
        float stormLon = eg.cloudDynamicsF.y / Rkm;
        float stormLat = eg.cloudDynamicsF.z / Rkm;
        float dl = (lon - stormLon) * cosLat * Rkm;
        float dt = (lat - stormLat) * Rkm;
        float cell = exp(-(dl * dl + dt * dt) / (radiusKm * radiusKm));
        mod *= 1.0 + 0.55 * storm * cell;
    }
    float frontStrength = clamp(eg.cloudDynamicsF.x, 0.0, 1.0);
    float frontWidth = max(eg.cloudDynamicsE.w, 1.0);
    if (frontStrength > 0.0) {
        vec2 fdir = vec2(eg.cloudDynamicsE.x, eg.cloudDynamicsE.y);
        float fl = length(fdir);
        if (fl > 1.0e-4) {
            fdir /= fl;
            float chartX = lon * cosLat * Rkm;
            float chartZ = lat * Rkm;
            float along = chartX * fdir.x + chartZ * fdir.y -
                          eg.cloudDynamicsE.z;
            float band = exp(-(along * along) / (frontWidth * frontWidth));
            mod *= 1.0 + 0.35 * frontStrength * band;
        }
    }
    return mod;
}

// Returns extinction coefficient (1/m) at a planet-fixed point for one layer.
// octaveCap bounds the fbm cost for shadow/light probes.
float earthCloudLayerExtinctionLod(vec3 pointPlanetFixed, vec4 layerA,
                                   vec4 layerB, int layerIndex,
                                   EarthGlobeUniform eg, float localWeatherMod,
                                   int octaveCap) {
    if (layerA.z <= 0.0 || layerA.w <= 0.0 || layerA.y <= 1.0) return 0.0;
    float r = length(pointPlanetFixed);
    if (r <= 1.0) return 0.0;
    float R = eg.atmosphereShape.x;
    float altitude = r - R;
    float h01 = (altitude - layerA.x) / layerA.y;
    if (h01 < 0.0 || h01 > 1.0) return 0.0;
    float vertical = earthCloudVerticalProfile(h01, layerB.z);
    if (vertical <= 0.0) return 0.0;
    vec3 dir = pointPlanetFixed / r;
    float effectiveTime = eg.earthCloudTime.x * eg.earthCloudTime.y;
    float windAngle = effectiveTime * (1.2e-4 *
        max(eg.earthCloudTime.z, 0.0) * layerB.y);
    float c = cos(windAngle);
    float s = sin(windAngle);
    dir = vec3(c * dir.x + s * dir.z, dir.y, -s * dir.x + c * dir.z);
    float closeness = clamp(1.0 - max(eg.cameraPlanetHi.w, 0.0) / 1500000.0,
                            0.0, 1.0);
    // Progressive refinement: large weather systems from orbit, finer cloud
    // structure as the camera descends through the atmosphere.
    float frequencyMix = mix(0.007, 0.022, closeness * closeness);
    float baseFrequency = max(R * layerB.x * frequencyMix, 0.5);
    vec3 seed = vec3(11.7, -7.3, 4.9) * float(layerIndex + 1);
    vec3 q = dir * baseFrequency + seed;
    q.y += h01 * (1.2 + 1.4 * layerB.z);
    int farOctaves = int(clamp(eg.renderDiagnostics2.z, 1.0, 4.0) + 0.5);
    int cap = clamp(octaveCap, 1, 4);
    int octaveCount = min(farOctaves, cap);
    if (closeness < 0.35) octaveCount = min(octaveCount, 2);
    float detail = earthCloudFbm(q, octaveCount);
    float fineFreq = mix(1.5, 4.0, closeness);
    float fineWeight = mix(0.10, 0.24, closeness);
    if (cap <= 2) {
        fineFreq = min(fineFreq, 2.0);
        fineWeight *= 0.3;
    }
    float fine = 0.5 + 0.5 * perlinNoise3D(q * fineFreq + vec3(3.1, 8.2, -5.7));
    float combined = detail * (1.0 - fineWeight) + fine * fineWeight;
    float coverage = clamp(layerA.z * localWeatherMod, 0.0, 1.0);
    if (coverage <= 1.0e-4) return 0.0;
    float threshold = 0.68 - 0.46 * coverage;
    float mass = earthCloudSmoothstep(threshold - 0.012,
                                      min(threshold + 0.075, 1.12), combined);
    if (mass <= 0.0) return 0.0;
    float core = 0.55 + 0.45 * 0.55 *
        earthCloudSmoothstep(0.15, 0.85, combined);
    float erosion = 1.0 - 0.35 * 0.45 *
        (1.0 - earthCloudSmoothstep(0.0, 0.35, mass));
    float densityNormalized = clamp(mass * vertical * core * erosion, 0.0, 1.0);
    return densityNormalized * layerB.w * layerA.w;
}

float earthCloudLayerExtinction(vec3 pointPlanetFixed, vec4 layerA, vec4 layerB,
                                int layerIndex, EarthGlobeUniform eg,
                                float localWeatherMod) {
    return earthCloudLayerExtinctionLod(pointPlanetFixed, layerA, layerB,
                                        layerIndex, eg, localWeatherMod, 4);
}

float earthCloudPhaseHG(float cosTheta, float g) {
    float gg = clamp(g, -0.95, 0.95);
    float g2 = gg * gg;
    float denom = pow(max(1.0 + g2 - 2.0 * gg * cosTheta, 1.0e-4), 1.5);
    return (1.0 - g2) / max(denom, 1.0e-4) / (4.0 * EARTH_ATMO_PI);
}

// March one cloud layer along [tStart,tEnd] front-to-back. Returns scattered
// radiance and the layer transmittance; bounds sampling by step count and
// early termination.
vec3 earthCloudMarchLayer(vec3 oHi, vec3 oLo, vec3 dir, vec3 sunDir,
                          vec3 sunColor, float sunIntensity,
                          EarthAtmoMedium medium, float tStart, float tEnd,
                          int steps, vec4 layerA, vec4 layerB, int layerIndex,
                          EarthGlobeUniform eg, float localWeatherMod,
                          vec3 layerAtmSun, float graze, int lightSteps,
                          out float transmittance) {
    transmittance = 1.0;
    if (tEnd <= tStart + 1.0e-3 || steps <= 0) return vec3(0.0);
    int count = clamp(steps, 2, 24);
    float dt = (tEnd - tStart) / float(count);
    vec3 color = vec3(0.0);
    float throughput = 1.0;
    float R = eg.atmosphereShape.x;
    float hgG = eg.earthCloudLightB.y;
    float multiScatter = eg.earthCloudLightB.z;
    float internalAtten = eg.earthCloudLightB.w;
    float cosSun = dot(dir, sunDir);
    float phaseForward = earthCloudPhaseHG(cosSun, hgG);
    vec3 tint = eg.cloudTint.rgb;
    float exposure = max(eg.earthCloudLightA.y, 0.0);
    float directIntensity = max(eg.earthCloudLightA.w, 0.0);
    float shadowStrength = clamp(eg.earthCloudLightA.z, 0.0, 1.0);
    // Deterministic interleaved-gradient jitter removes step banding without
    // temporal accumulation (direct seek still equals playback).
    float jitter = fract(52.9829189 * fract(dot(gl_FragCoord.xy,
                                   vec2(0.06711056, 0.00583715))));
    float jitterAmp = 0.30 * (1.0 - clamp(graze, 0.0, 1.0));
    int densityCap = graze > 0.3 ? 2 : 4;
    for (int i = 0; i < 24; ++i) {
        if (i >= count) break;
        float t = tStart + (float(i) + 0.5 + jitterAmp * (jitter - 0.5)) * dt;
        vec3 raw = oHi + dir * t;
        float radius = 0.0;
        vec3 p = earthApplyRadialResidual(raw, oLo, radius);
        float altitude = radius - R;
        if (altitude < -500.0) continue;
        float sigma = earthCloudLayerExtinctionLod(p, layerA, layerB,
                                                   layerIndex, eg,
                                                   localWeatherMod, densityCap);
        if (sigma <= 1.0e-6) continue;
        // Sunlight absorption through the remaining cloud column: bounded
        // analytic extinction from the local sample density (optionally one
        // cheap extra sample at higher quality). Atmospheric sun transmittance
        // is evaluated once per cloud layer ray segment.
        float thickness = max(layerA.y, 10.0);
        float sunUp = max(dot(normalize(p), sunDir), 0.0);
        float shadowTau = sigma * thickness *
            (0.35 + 0.45 * sunUp) * (0.55 + 0.45 * max(cosSun, 0.0));
        if (lightSteps > 1) {
            float d = thickness * 0.55;
            vec3 sp = p + sunDir * d;
            float sDensity = earthCloudLayerExtinctionLod(sp, layerA, layerB,
                                                          layerIndex, eg,
                                                          localWeatherMod, 2);
            shadowTau = 0.6 * shadowTau + 0.4 * sDensity * thickness;
        }
        float shadow = exp(-clamp(shadowTau * internalAtten *
                                  (0.35 + 0.65 * shadowStrength), 0.0, 40.0));
        vec3 atmSun = layerAtmSun;
        // Direct scattering (isotropic cloud-particle core + HG forward lobe)
        // keeps sunlit cloud tops bright while looking away from the sun.
        float phase = 0.15 + 0.80 * phaseForward + 0.15 * max(cosSun, 0.0);
        vec3 direct = sunColor * sunIntensity * atmSun * shadow *
                      phase * directIntensity;
        // Multiple scattering / sky fill (kept below direct sun so cloud
        // structure shows light/shadow contrast).
        vec3 ambient = sunColor * sunIntensity * atmSun *
            vec3(0.78, 0.84, 0.94) *
            (0.17 + 0.24 * multiScatter) * (0.35 + 0.65 * sunUp);
        ambient += vec3(0.018, 0.025, 0.044) * (0.4 + 0.6 * max(sunUp, 0.0));
        vec3 sampleLit = max((direct + ambient) * tint * exposure, vec3(0.0));
        float stepT = exp(-clamp(sigma * dt, 0.0, 40.0));
        float alpha = 1.0 - stepT;
        color += throughput * alpha * sampleLit;
        throughput *= stepT;
        if (throughput < 0.01) break;
    }
    transmittance = clamp(throughput, 0.0, 1.0);
    return color;
}

// Cloud shadow transmittance from a surface point toward the sun (bounded,
// fixed 2 samples per layer by default).
float earthCloudSunShadow(vec3 surfacePoint, vec3 sunDir,
                          EarthGlobeUniform eg) {
    if (eg.cloudTint.w < 0.5) return 1.0;
    vec3 d = normalize(sunDir);
    float R = eg.atmosphereShape.x;
    float tau = 0.0;
    float surfaceWeatherMod = earthCloudWeatherMod(normalize(surfacePoint), eg);
    for (int layer = 0; layer < 3; ++layer) {
        vec4 A;
        vec4 B;
        if (layer == 0) { A = eg.cloudLayerLowA; B = eg.cloudLayerLowB; }
        else if (layer == 1) { A = eg.cloudLayerMidA; B = eg.cloudLayerMidB; }
        else { A = eg.cloudLayerHighA; B = eg.cloudLayerHighB; }
        if (A.z <= 0.0 || A.w <= 0.0 || A.y <= 1.0) continue;
        float r0 = R + A.x;
        float r1 = R + A.x + A.y;
        float enter = 0.0;
        float exit = 0.0;
        if (!earthCloudShellInterval(surfacePoint, vec3(0.0), d, r0, r1,
                                     length(surfacePoint), enter, exit))
            continue;
        const int shadowSteps = 3;
        float dt = (exit - enter) / float(shadowSteps);
        for (int s = 0; s < shadowSteps; ++s) {
            float t = enter + (float(s) + 0.5) * dt;
            vec3 p = surfacePoint + d * t;
            float sigma = earthCloudLayerExtinctionLod(p, A, B, layer, eg,
                                                        surfaceWeatherMod, 2);
            tau += sigma * dt;
        }
    }
    return exp(-clamp(tau * max(eg.earthCloudLightC.w, 0.0), 0.0, 40.0));
}

#endif // EARTH_CLOUDS_GLSL
