#ifndef WEATHER_SNOW_GLSL
#define WEATHER_SNOW_GLSL

// ── Dynamic ground snow (src/world/weather/SnowSettings) ─────────────────────────────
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

bool climateSnowActive() {
    return sky.climateSnow.x > 0.5;
}

float climateSnowAccumScale() {
    if (!climateSnowActive()) return 1.0;
    return clamp(sky.climateSnow.w, 0.0, 3.0);
}

// Spatial Phase 8 snow modulation from the compact SkyUniform climate block.
// Windward slopes gain orographic snow, leeward rain-shadow faces lose it,
// sun-facing slopes melt faster, and snowMeltScale reduces retention. The
// factor is clamped to [0,1] so the existing conservative snow depth bound is
// only expanded by the explicit accumulation scale.
float climateSnowSpatialFactor(vec3 n) {
    if (!climateSnowActive()) return 1.0;
    vec2 wind = sky.climateSnow.yz;
    float windLen = length(wind);
    wind = windLen > 1.0e-5 ? wind / windLen : vec2(0.0, 1.0);
    vec2 nXZ = vec2(n.x, n.z);
    float windward = clamp(-dot(nXZ, wind), 0.0, 1.0);
    float leeward = clamp(dot(nXZ, wind), 0.0, 1.0);
    vec3 sunDir = sky.climateSolar.xyz;
    float sunLen = length(sunDir);
    sunDir = sunLen > 1.0e-5 ? sunDir / sunLen : vec3(0.0, 1.0, 0.0);
    float solarFace = clamp(dot(n, sunDir), 0.0, 1.0);
    float precip = clamp(
        1.0 - 0.55 * sky.climateAtmosphere.z * leeward +
        0.25 * sky.climateAtmosphere.y * windward, 0.15, 1.0);
    float meltScale = clamp(sky.climateSnowMelt.x, 0.0, 4.0);
    float meltRetention = clamp(1.0 - 0.20 * max(meltScale - 1.0, 0.0),
                                0.20, 1.0);
    float solarShade = clamp(
        1.0 - 0.30 * solarFace * sky.climateAtmosphere.w, 0.35, 1.0);
    return clamp(precip * meltRetention * solarShade, 0.0, 1.0);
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
    if (climateSnowActive()) {
        baseTemperature += sky.snowLapseRateCPerKm *
                           sky.climateSnowMelt.y * 0.001;
        baseTemperature += (clamp(sky.climateSnowMelt.x, 0.0, 4.0) - 1.0) * 1.5;
    }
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
    float spatialFactor = climateSnowSpatialFactor(n);
    float accumScale = climateSnowAccumScale();

    presence = clamp(coverage * amount * spatialFactor * accumScale, 0.0, 1.0);
    // Deeper drifts on flat ground, thinner on moderate slopes, with an
    // organic depth variation from the same noise field. A wind-blown
    // sastrugi term adds directional accumulation ridges (periodic in world
    // space, deterministic) while compaction/loose variation comes from the
    // same smooth noise; the conservative 1.35 bound still covers it.
    float flatness = mix(0.55, 1.0, clamp(n.y, 0.0, 1.0));
    float sastrugi = 0.5 + 0.5 * sin(p.x * 0.071 + p.z * 0.113 +
                                     noise01 * 3.1);
    float compaction = 0.88 + 0.18 * smoothstep(0.35, 0.75, noise01);
    height = sky.snowMaxHeight * amount * coverage * spatialFactor * accumScale *
             (0.85 + 0.30 * noise01 + 0.10 * sastrugi) * flatness * compaction;
}

float snowHeight(vec3 p, vec3 n);

// Volumetric snow layer: a bounded shell on the positive (outside) side of
// the base field, with physical thickness h in metres. Negative inside the
// snow volume; `procSdLayerShell(dBase, h) = max(-dBase, dBase - h)`.
float snowLayerShellSdf(vec3 p, float baseSdf, vec3 baseNormal) {
    float h = snowHeight(p, baseNormal);
    if (!(h > 0.0)) return 1.0e4;
    return max(-baseSdf, baseSdf - h);
}

// Combined terrain + snow volume: union of the base solid and the snow shell.
// The zero set is the outer snow surface (baseSdf = h, identical to
// baseSdf - h), while the explicit shell makes the snow contribution a real
// volumetric layer with independent thickness/provenance for shading and
// secondary rays.
float snowCombinedField(vec3 p, float baseSdf, vec3 baseNormal) {
    float h = snowHeight(p, baseNormal);
    if (!(h > 0.0)) return baseSdf;
    float shell = max(-baseSdf, baseSdf - h);
    return min(baseSdf, shell);
}

// Snow layer provenance/weight at a sample: 1 inside the snow volume, fading
// across the shell boundary. Used by layer/debug inspection.
float snowLayerWeight(vec3 p, float baseSdf, vec3 baseNormal) {
    float h = snowHeight(p, baseNormal);
    if (!(h > 0.0)) return 0.0;
    return clamp(1.0 - abs(baseSdf - 0.5 * h) / max(0.5 * h, 1.0e-4),
                 0.0, 1.0);
}

// Melt-crust wetness factor [0,1] for the existing snow layer. Derived from
// the same altitude temperature, organic noise and slope model as
// snowSample(): 0 when frozen, rising toward 1 around the freezing/melting
// boundary while snow coverage still exists, and fading to 0 at full melt.
// This is a shading response only (it does not change snow geometry or its
// conservative Lipschitz bound).
float snowWetness(vec3 p, vec3 n) {
    if (!snowActive()) return 0.0;
    float slope = smoothstep(sky.snowSlopeStart, sky.snowSlopeFull,
                             clamp(n.y, 0.0, 1.0));
    if (slope <= 0.0) return 0.0;
    float baseTemperature = sky.snowTemperatureC -
        sky.snowLapseRateCPerKm * (p.y - sky.snowReferenceAltitude) * 0.001;
    if (climateSnowActive()) {
        baseTemperature += sky.snowLapseRateCPerKm *
                           sky.climateSnowMelt.y * 0.001;
        baseTemperature += (clamp(sky.climateSnowMelt.x, 0.0, 4.0) - 1.0) * 1.5;
    }
    if (baseTemperature > sky.snowMeltTempC + sky.snowTemperatureJitterC)
        return 0.0;
    float noise01 = snowNoise01(p);
    float temperature =
        baseTemperature + (noise01 * 2.0 - 1.0) * sky.snowTemperatureJitterC;
    float span = max(sky.snowMeltTempC - sky.snowFreezeTempC, 0.01);
    float tempCoverage = clamp((sky.snowMeltTempC - temperature) / span,
                               0.0, 1.0);
    tempCoverage = tempCoverage * tempCoverage * (3.0 - 2.0 * tempCoverage);
    float melt01 = clamp((temperature - sky.snowFreezeTempC) / span,
                         0.0, 1.0);
    melt01 = melt01 * melt01 * (3.0 - 2.0 * melt01);
    float gate = smoothstep(0.02, 0.35, tempCoverage);
    float meltScale = climateSnowActive()
        ? clamp(sky.climateSnowMelt.x, 0.0, 2.0) : 1.0;
    return clamp(melt01 * gate * slope * meltScale *
                 clamp(sky.snowAmount, 0.0, 1.0), 0.0, 1.0);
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
    float accum = climateSnowActive()
        ? max(climateSnowAccumScale(), 1.0) : 1.0;
    return max(sky.snowAmount, 0.0) * max(sky.snowMaxHeight, 0.0) * 1.35 *
           accum;
}

// Conservative world-space Lipschitz bound of snowHeight(p, n(p)) with respect
// to world position. `normalLip` is an upper bound on ||D n||_2 of the base
// normal map (||Dn_y|| <= ||Dn||; passed by the march from the trilinear cell
// Hessian / raw gradient). Every factor of the snow height formula is bounded
// separately:
//   * noise01 = 0.5 + 0.5*perlin3D(p*scale): L = 0.5 * 21.25 * scale.
//   * base temperature gradient |lapse|*0.001 C/m; jitter adds 2*jitter*Ln.
//   * tempCoverage smoothstep slope <= 1.5/span; slope smoothstep slope
//     <= 1.5/|slopeFull-slopeStart| times `normalLip`.
//   * sastrugi = 0.5+0.5*sin(0.071x + 0.113z + 3.1*noise01):
//     L <= 0.5*(sqrt(0.071^2+0.113^2) + 3.1*Ln).
//   * f2 = 0.85+0.30*noise01+0.10*sastrugi (max 1.25)
//   * flatness = mix(0.55,1,clamp(n.y)): L <= 0.45*normalLip
//   * compaction = 0.88+0.18*smoothstep(0.35,0.75,noise01):
//     L <= 0.18*(1.5/0.40)*Ln
// Product rule with max factors (coverage<=1, f2<=1.25, flatness<=1,
// compaction<=1.06) yields:
//   L_h = amp * (1.325*L_cov + 1.06*L_f2 + 1.325*L_flat + 1.25*L_comp).
float snowHeightLipschitzWorld(float normalLip) {
    if (!snowActive()) return 0.0;
    const float amp = max(sky.snowAmount, 0.0) * max(sky.snowMaxHeight, 0.0);
    if (!(amp > 0.0)) return 0.0;
    const float noiseScale = max(sky.snowNoiseScale, 1.0e-5);
    const float Lnoise = 10.625 * noiseScale;
    const float aT = abs(sky.snowLapseRateCPerKm) * 0.001;
    const float LT = aT + 2.0 * abs(sky.snowTemperatureJitterC) * Lnoise;
    const float span = max(sky.snowMeltTempC - sky.snowFreezeTempC, 0.01);
    const float Ltemp = (1.5 / span) * LT;
    const float slopeLip = 1.5 /
        max(abs(sky.snowSlopeFull - sky.snowSlopeStart), 1.0e-5);
    const float Lslope = slopeLip * max(normalLip, 0.0);
    const float Lcov = Ltemp + Lslope;
    const float Lsastrugi = 0.5 * (0.1335365 + 3.1 * Lnoise);
    const float Lf2 = 0.30 * Lnoise + 0.10 * Lsastrugi;
    const float Lflat = 0.45 * max(normalLip, 0.0);
    const float Lcomp = 0.18 * (1.5 / 0.40) * Lnoise;
    float baseOptional = 1.325 * Lcov + 1.06 * Lf2 + 1.325 * Lflat +
                         1.25 * Lcomp;
    if (!climateSnowActive()) return amp * baseOptional;
    float accum = max(climateSnowAccumScale(), 1.0);
    float Lspatial = (0.55 * clamp(sky.climateAtmosphere.z, 0.0, 2.0) +
                      0.25 * clamp(sky.climateAtmosphere.y, 0.0, 3.0) +
                      0.30 * clamp(sky.climateAtmosphere.w, 0.0, 1.5)) *
                     max(normalLip, 0.0);
    // product rule: height = h0 * spatial(n); f <= 1, |grad h0| <= baseOptional,
    // max h0 <= 1.35 * amp.
    return accum * (amp * baseOptional + 1.35 * amp * Lspatial);
}

// Feature wavelength of the height field (metres). Used by the conservative
// march step and to keep the root AABB tight.
float snowFeatureWavelength() {
    return 0.5 / max(sky.snowNoiseScale, 1.0e-5);
}

#endif // WEATHER_SNOW_GLSL
