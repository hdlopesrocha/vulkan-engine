#ifndef ATMOSPHERE_CHEAP_GLSL
#define ATMOSPHERE_CHEAP_GLSL

// Lightweight analytic atmosphere helpers for the RADV-sensitive water-only
// octree shader. The full physical LUT (AtmosphereLut.glsl) stays in the sky,
// solid and post paths; the water pipeline uses the same coefficients and
// day/night behaviour without adding sampler3D call graphs to its already large
// split-shading module.
//
// Function names intentionally match AtmosphereLut.glsl so the shared
// RaymarchShadeBody/Reflection/Refraction call sites compile unchanged under
// either implementation.

vec3 atmosphereCheapNormalize(vec3 v, vec3 fallback) {
    float l2 = dot(v, v);
    return l2 > 1.0e-12 ? v * inversesqrt(l2) : fallback;
}

vec3 atmosphereSunAttenuation(vec3 sunDir, float altitudeMeters) {
    if (sky.atmosphereEnabled == 0u || sky.atmosphereModel.x < 0.5) return vec3(1.0);
    float strength = clamp(sky.atmosphereLighting.x, 0.0, 1.0);
    if (strength <= 0.001) return vec3(1.0);
    vec3 s = atmosphereCheapNormalize(sunDir, vec3(0.0, 1.0, 0.0));
    float sinEl = s.y;
    float airmass = 1.0 / max(sinEl + 0.08, 0.06);
    float altScale = exp(-clamp(altitudeMeters, 0.0, 60000.0) /
                          max(sky.atmosphereHeight, 1.0) * 0.65);
    vec3 beta = sky.scatterRayleigh + sky.scatterMie;
    vec3 tau = beta * max(sky.atmosphereHeight, 1.0) * airmass * altScale;
    tau += vec3(0.65, 1.0, 0.30) * (1.4e-6 * max(sky.atmosphereModel.y, 0.0)) *
           26000.0 * airmass * 0.25;
    return mix(vec3(1.0), exp(-clamp(tau, vec3(0.0), vec3(40.0))), strength);
}

vec3 atmosphereAmbientTint(vec3 sunDir, float altitudeMeters) {
    if (sky.atmosphereEnabled == 0u || sky.atmosphereModel.x < 0.5) return vec3(1.0);
    float strength = clamp(sky.atmosphereLighting.y, 0.0, 1.0);
    if (strength <= 0.001) return vec3(1.0);
    float day = smoothstep(-0.20, 0.20, sunDir.y);
    float high = smoothstep(0.02, 0.35, sunDir.y);
    vec3 dayTint = mix(vec3(1.03, 0.82, 0.64), vec3(0.74, 0.88, 1.0), high);
    vec3 nightTint = vec3(0.36, 0.46, 0.72);
    vec3 mixedTint = mix(nightTint, dayTint, day);
    float exposure = mix(0.45, 1.0, day);
    return mix(vec3(1.0), mixedTint * exposure, strength);
}

vec3 atmosphereSkyEnvironment(vec3 dir, vec3 sunDir, float altitudeMeters) {
    vec3 d = atmosphereCheapNormalize(dir, vec3(0.0, 1.0, 0.0));
    vec3 s = atmosphereCheapNormalize(sunDir, vec3(0.0, 1.0, 0.0));
    float t = pow(clamp(d.y * 0.5 + 0.5, 0.0, 1.0), max(sky.exponent, 0.01));
    vec3 fallback = mix(sky.horizonColor, sky.zenithColor, t);
    if (sky.atmosphereEnabled == 0u || sky.atmosphereModel.x < 0.5) return fallback;
    float mu = clamp(dot(d, s), -1.0, 1.0);
    float phaseR = (3.0 / (16.0 * 3.14159265)) * (1.0 + mu * mu);
    float g = clamp(sky.scatterMieG, -0.95, 0.95);
    float g2 = g * g;
    float phaseM = (1.0 - g2) /
        max(pow(max(1.0 + g2 - 2.0 * g * mu, 1.0e-4), 1.5), 1.0e-4) *
        0.0795774715;
    vec3 beta = max(sky.scatterRayleigh, vec3(0.0)) * phaseR +
                max(sky.scatterMie, vec3(0.0)) * phaseM;
    vec3 sunT = atmosphereSunAttenuation(s, altitudeMeters);
    vec3 dayCol = beta * sunT * 165.0 * (0.32 + 0.68 * clamp(d.y, 0.0, 1.0));
    float lowSun = 1.0 - smoothstep(-0.05, 0.30, s.y);
    float horizon = pow(clamp(1.0 - abs(d.y), 0.0, 1.0), 4.0);
    dayCol *= mix(vec3(1.0), vec3(1.35, 0.82, 0.52), lowSun * horizon * 0.65);
    float day = smoothstep(-0.20, 0.20, s.y);
    vec3 night = mix(sky.nightHorizonColor, sky.nightZenithColor, t) *
                 clamp(sky.nightIntensity, 0.0, 1.0);
    return mix(night, max(dayCol, vec3(0.0)), day);
}

#endif // ATMOSPHERE_CHEAP_GLSL
