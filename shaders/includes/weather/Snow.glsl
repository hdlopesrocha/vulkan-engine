#ifndef WEATHER_SNOW_GLSL
#define WEATHER_SNOW_GLSL

// ── Dynamic ground snow (weather/SnowSettings) ─────────────────────────────
// Snow is procedural and never stored in the octree. The terrain raymarch
// treats it as a field offset on top of the base surface:
//
//     F_snow(p) = F_terrain(p) - snowHeight(p, n_base)
//
// so the marched isosurface, depth, shadows and SDF occlusion all sit on the
// snow surface. The solid shading path blends the same coverage into albedo/
// roughness and uses the snow-height gradient for the normal. Temperature is
// altitude-dependent, fades between meltTempC and freezeTempC, and is gated by
// the upward surface normal so steep mountain faces stay bare.
//
// Requires: the canonical SkyUniform block as `sky` (set 0 binding 6) and
// Perlin noise (included below, guarded). Included by SolidSurface.glsl and
// RaymarchPrelude.glsl so raster and raymarch shading stay identical.

#include "../noise/Perlin.glsl"

// Authored snow material (assets/textures/Snow_001) in the scene texture array.
// Dynamic snow keeps its procedural depth field, but the visible surface
// samples this material's COLOR/NORMAL/ROUGH/OCC maps so the snowfield has
// authored detail instead of a flat sky.snowColor wash.
const int SNOW_MATERIAL_INDEX = 9;

bool snowActive() {
    return sky.snowEnabled != 0u && sky.snowAmount > 0.0 &&
           sky.snowMaxHeight > 0.0;
}

// One smooth, low-frequency sample drives both the organic temperature
// boundary and the accumulation-depth variation. The old two-octave field
// added sub-cell detail that made the partial-snow edge speckle at the coarse
// terrain leaf sizes; the albedo texture provides the fine detail instead.
float snowNoise01(vec3 p) {
    float n = fbm(p * max(sky.snowNoiseScale, 1.0e-5), 1, 0.5, 2.0);
    return clamp(0.5 + 0.5 * n, 0.0, 1.0);
}

// One snow sample. `presence` is the albedo coverage in [0,1] (amount applied);
// `height` is the geometric offset in metres. `n` must be the BASE terrain
// normal, not the snow-perturbed normal: slope coverage is a property of the
// ground under the snow.
void snowSample(vec3 p, vec3 n, out float presence, out float height,
                out float noise01) {
    presence = 0.0;
    height = 0.0;
    noise01 = 0.0;
    if (!snowActive()) return;

    // Slope is noise-free: reject bare steep faces before any noise tap.
    float slope = smoothstep(sky.snowSlopeStart, sky.snowSlopeFull,
                             clamp(n.y, 0.0, 1.0));
    if (slope <= 0.0) return;

    // Base temperature at this altitude. If even the coldest possible jitter
    // stays above the melt point, there can be no snow: reject before Perlin.
    float baseTemperature = sky.snowTemperatureC -
        sky.snowLapseRateCPerKm * (p.y - sky.snowReferenceAltitude) * 0.001;
    if (baseTemperature > sky.snowMeltTempC + sky.snowTemperatureJitterC) return;

    noise01 = snowNoise01(p);
    float temperature =
        baseTemperature + (noise01 * 2.0 - 1.0) * sky.snowTemperatureJitterC;

    // +melt -> 0, -freeze -> 1. The explicit smoothstep form stays defined
    // even if a caller authors melt <= freeze (the CPU clamps it too).
    float span = max(sky.snowMeltTempC - sky.snowFreezeTempC, 0.01);
    float tempCoverage = clamp((sky.snowMeltTempC - temperature) / span,
                               0.0, 1.0);
    tempCoverage = tempCoverage * tempCoverage * (3.0 - 2.0 * tempCoverage);

    float coverage = tempCoverage * slope;
    float amount = max(sky.snowAmount, 0.0);

    presence = clamp(coverage * amount, 0.0, 1.0);
    // Deeper drifts on flat ground, thinner on moderate slopes, with an
    // organic depth variation from the same noise field.
    float flatness = mix(0.55, 1.0, clamp(n.y, 0.0, 1.0));
    height = sky.snowMaxHeight * amount * coverage *
             (0.85 + 0.30 * noise01) * flatness;
}

float snowPresence(vec3 p, vec3 n) {
    float presence, height, noise01;
    snowSample(p, n, presence, height, noise01);
    return presence;
}

float snowHeight(vec3 p, vec3 n) {
    float presence, height, noise01;
    snowSample(p, n, presence, height, noise01);
    return height;
}

// Gradient of the snow height field in world space. Snow depth varies over
// tens of metres, so a 0.35 m tetrahedron stencil gives a stable, smooth
// surface normal at a negligible cost.
vec3 snowHeightGradient(vec3 p, vec3 baseN) {
    const vec3 kTetra[4] = vec3[4](
        vec3( 0.57735026919,  0.57735026919,  0.57735026919),
        vec3( 0.57735026919, -0.57735026919, -0.57735026919),
        vec3(-0.57735026919,  0.57735026919, -0.57735026919),
        vec3(-0.57735026919, -0.57735026919,  0.57735026919)
    );
    const float eps = 0.35;
    float h0 = snowHeight(p, baseN);
    vec3 grad = vec3(0.0);
    for (int i = 0; i < 4; ++i) {
        vec3 q = p + kTetra[i] * eps;
        grad += (snowHeight(q, baseN) - h0) * kTetra[i];
    }
    return grad * (3.0 / (4.0 * eps));
}

// Shading normal of the snow surface for the raster path (or any caller that
// starts from the base normal). The field normal is F = base - snow, so its
// gradient is baseN - grad(snow).
vec3 snowSurfaceNormal(vec3 p, vec3 baseN) {
    if (!snowActive()) return baseN;
    vec3 n = baseN - snowHeightGradient(p, baseN);
    float len = dot(n, n);
    return len > 1.0e-12 ? normalize(n) : baseN;
}

// Add the snow gradient to an already-computed field normal (raymarch path).
vec3 snowAdjustNormal(vec3 p, vec3 baseN, vec3 fieldN) {
    if (!snowActive()) return fieldN;
    vec3 n = fieldN - snowHeightGradient(p, baseN);
    float len = dot(n, n);
    return len > 1.0e-12 ? normalize(n) : fieldN;
}

// Conservative bound used by the raymarch step and root rejection box.
float snowHeightBound() {
    return max(sky.snowAmount, 0.0) * max(sky.snowMaxHeight, 0.0) * 1.35;
}

// Feature wavelength of the height field (metres). Used by the conservative
// march step and to keep the root AABB tight.
float snowFeatureWavelength() {
    return 0.5 / max(sky.snowNoiseScale, 1.0e-5);
}

#endif // WEATHER_SNOW_GLSL
