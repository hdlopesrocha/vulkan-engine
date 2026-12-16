#ifndef MOON_ATMOSPHERE_GLSL
#define MOON_ATMOSPHERE_GLSL

// Atmospheric helpers for the Moon: airmass/transmittance (shared with the
// existing celestial model), atmospheric haze metric and the analytic lunar
// halo. Requires the canonical SkyUniform block as `sky`.

const float CELESTIAL_PI = 3.14159265358979323846;

// Relative optical airmass (Kasten & Young 1989), clamped to the range the
// formula is meaningful in. 1 at the zenith, ~38 at the horizon.
float celestialAirmass(float elevationRadians) {
    float e = clamp(degrees(elevationRadians), 0.0, 90.0);
    float m = 1.0 / (sin(elevationRadians) + 0.50572 * pow(e + 6.07995, -1.6364));
    return clamp(m, 1.0, 40.0);
}

// Per-channel transmittance between the observer and a celestial source.
// Reuses the scene's Rayleigh/Mie coefficients, scale height and the existing
// homogeneous distance-haze density (so haze dims/contrasts the Moon through
// the same atmosphere block; no second scattering model).
vec3 celestialTransmittance(vec3 dir) {
    if (sky.atmosphereEnabled == 0u) return vec3(1.0);
    float m = celestialAirmass(max(dir.y, 0.0));
    float H = max(sky.atmosphereHeight, 1.0);
    vec3 beta = max(sky.scatterRayleigh, vec3(0.0)) +
                max(sky.scatterMie, vec3(0.0));
    vec3 tau = beta * (H * m);
    tau += vec3(max(sky.fogDistanceDensity, 0.0) * (H * m));
    return exp(-clamp(tau, vec3(0.0), vec3(40.0)));
}

// Authored atmospheric haze metric (0..1) from the existing fog/haze fields.
float celestialHaze() {
    if (sky.atmosphereEnabled == 0u) return 0.0;
    const float densityHaze = max(sky.fogDensity, 0.0) * 1.2e4;
    const float distanceHaze = max(sky.fogDistanceDensity, 0.0) * 1.5e5;
    return clamp(densityHaze + distanceHaze, 0.0, 1.0);
}

// Subtle physically motivated atmospheric halo around the apparent Moon.
// Depends on Moon brightness, atmospheric haze/transmittance and elevation;
// radius/intensity are authored from MoonSettings. Evaluated analytically in
// the sky shaders before clouds, so it blends with sky radiance and is occluded
// by clouds without a render pass.
vec3 celestialMoonHalo(vec3 dir) {
    if (sky.moonEnabled == 0u || sky.moonHaloParams.x < 0.5 ||
        sky.moonHaloParams.y <= 0.0001) return vec3(0.0);
    vec3 appDir = sky.moonApparentDirection;
    float dlen2 = dot(appDir, appDir);
    appDir = (dlen2 > 1.0e-10) ? appDir * inversesqrt(dlen2)
                               : normalize(sky.moonDirection);
    vec3 d = normalize(dir);
    float angle = acos(clamp(dot(d, appDir), -1.0, 1.0));
    float radius = max(sky.moonHaloParams.z, 1.0e-3);
    float x = angle / radius;
    if (x > 6.0) return vec3(0.0);
    float core = exp(-x * x * 1.6);
    float wide = exp(-x * 0.9) * 0.18;
    float profile = core * 0.82 + wide;
    float fade = 1.0 - smoothstep(4.0, 6.0, x);
    float haze = clamp(sky.moonAtmosphereParams.w, 0.0, 1.0);
    float elevDeg = sky.moonHaloParams.w;
    float horizonWeight = 1.0 - smoothstep(0.0, 35.0, max(elevDeg, 0.0));
    float amp = sky.moonHaloParams.y * (0.025 + 0.11 * haze) *
                (0.75 + 0.6 * horizonWeight);
    vec3 tint = max(sky.moonTint, vec3(0.0));
    vec3 trans = clamp(sky.moonTransmittance.rgb, vec3(0.0), vec3(1.0));
    tint *= mix(vec3(1.0), trans, 0.55);
    float above = smoothstep(-0.04, 0.04, d.y);
    return tint * (max(sky.moonBrightness, 0.0) * amp * profile * fade * above);
}

#endif // MOON_ATMOSPHERE_GLSL
