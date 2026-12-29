#ifndef ATMOSPHERE_GLSL
#define ATMOSPHERE_GLSL

#include "MoonAtmosphere.glsl"

// ── Atmospheric depth fog, height fog, aerial perspective and scattering ───
//
// One analytic model shared by every consumer (post composite, terrain,
// vegetation, water, sky probes) so geometry, fog, scattering and the sky
// always agree at the horizon.
//
// Model
//   * Exponential height fog:      rho(y) = rho0 * exp(-falloff * (y - refY))
//     The density profile is integrated in closed form along the view ray
//     (atmosphereRayIntegral), NOT sampled: no marching, no banding, exact for
//     vertical, horizontal and arbitrarily long rays.
//   * Homogeneous distance fog:    one extra exp(-rho0 * L) term folded into the
//     same optical depth so thin high-altitude air still hazes with distance.
//   * Rayleigh + Mie single scatter: per-channel extinction
//     tau = (betaR + betaM) * integral(rho_atm) with a Henyey-Greenstein Mie
//     phase and the Rayleigh (1 + mu^2) phase. The sun path through the same
//     exponential layer gives the transmittance that reddens the sun at low
//     elevation, so sunrise/sunset falls out of the model instead of being
//     art-directed.
//   * Aerial perspective:  L = L_surface * T + L_inscatter * (1 - T)
//     with L_inscatter tied to the sky radiance along the SAME direction, so a
//     distant mountain fades into the sky it is silhouetted against rather than
//     into an unrelated fog colour (no horizon seam).
//   * Cloud shadow transmittance: the in-scatter is modulated by the cloud sun
//     transmittance (Clouds.glsl::cloudSunTransmittance), which is the same
//     term that darkens terrain and vegetation. A cloud passing overhead
//     therefore dims the ground, the air and the light shafts coherently.
//
// All entry points are branch-free with respect to the quality tier and clamp
// their inputs: zero fog, absurd fog, sub-surface cameras, vertical rays and
// 100 km rays all produce finite values in [0, 1] for transmittance.
//
// Requires: the SkyUniform block as `sky` (set=0 binding=6 in the scene set,
// binding=21 in the post-process set). Deliberately free of any dependency on
// `ubo` (UniformObject) so the post-process composite can include it: every
// function takes the sun direction and ray origin explicitly.

// Luminance weights used to re-normalise the physical scatter tint to the
// local sky radiance (keeps fog and sky in the same exposure range).
const vec3 ATMOSPHERE_LUMA = vec3(0.2126, 0.7152, 0.0722);

// Largest optical depth we ever hand to exp(-tau). exp(-40) ~ 4e-18 is already
// "opaque"; clamping keeps every downstream mix finite and avoids denormals.
const float ATMOSPHERE_MAX_OPTICAL_DEPTH = 40.0;

// (1 - exp(-x)) / x, evaluated with a Taylor series near 0 where the direct
// quotient loses all its precision (and 0/0 at exactly x == 0).
// This is the height-integral shape factor: the ray-integrated density of an
// exponential profile relative to a uniform one.
float atmosphereDecayShape(float x) {
    float ax = abs(x);
    if (ax < 1.0e-3) {
        // 1 - x/2 + x^2/6 - x^3/24
        return 1.0 - 0.5 * x + x * x * (1.0 / 6.0) - x * x * x * (1.0 / 24.0);
    }
    return (1.0 - exp(-x)) / x;
}

// ∫_0^length exp(-falloff * (originY + dirY*t - refAlt)) dt
//
// Returns the integrated density in "metres of unit density": multiply by a
// density in 1/m to get an optical depth. Closed form:
//   rho(base) * (1 - exp(-falloff*dirY*L)) / (falloff*dirY)
// which is written as rho(base) * L * shape(falloff*dirY*L) so the
// horizontal / zero-falloff limit is the same expression with shape -> 1.
//
// The base density exponent is clamped: a camera far below the reference
// altitude (or a silly falloff) must saturate to "opaque", never reach inf^2.
float atmosphereRayIntegral(float originY, float dirY, float length,
                            float refAlt, float falloff) {
    if (length <= 0.0) return 0.0;
    float f = max(falloff, 0.0);
    if (f < 1.0e-9) {
        return length; // homogeneous layer
    }
    float base = exp(clamp(-f * (originY - refAlt), -60.0, 60.0));
    float x = f * dirY * length;
    float value = base * length * atmosphereDecayShape(x);
    // Guard the only remaining overflow path (huge base * huge length).
    if (isnan(value) || isinf(value)) return 1.0e24;
    return max(value, 0.0);
}

// Sun transmittance through the exponential atmosphere from `pos` toward the
// sun. Uses the same layer as the view ray so sunrise/sunset tinting is
// consistent with the view-path extinction. The path is capped at the top of
// the layer: once the ray leaves the atmosphere there is nothing left to
// attenuate, which is what makes exp() saturate instead of exploding.
vec3 atmosphereSunTransmittance(vec3 pos, vec3 sunDir) {
    float scaleH = max(sky.atmosphereHeight, 1.0);
    float falloff = 1.0 / scaleH;
    // Path length until the ray passes the top of the scattering layer.
    float top = max(sky.fogReferenceAltitude + scaleH * 12.0 - pos.y, 0.0);
    float length = (sunDir.y > 1.0e-4) ? min(top / sunDir.y, 300000.0)
                                       : 300000.0;
    float h = atmosphereRayIntegral(pos.y, sunDir.y, length,
                                    sky.fogReferenceAltitude, falloff);
    // Phase 9 ozone/Chappuis absorption: a separate Gaussian-like upper layer
    // (25 km centre, 15 km e-folding) whose strength is sky.atmosphereModel.y.
    float ozoneH = atmosphereRayIntegral(pos.y, sunDir.y, length,
                                         25000.0, 1.0 / 15000.0);
    vec3 ozoneCoeff = vec3(0.65, 1.0, 0.30) * (1.4e-6 * max(sky.atmosphereModel.y, 0.0));
    vec3 tau = (sky.scatterRayleigh + sky.scatterMie) * h + ozoneCoeff * ozoneH;
    tau = clamp(tau, vec3(0.0), vec3(ATMOSPHERE_MAX_OPTICAL_DEPTH));
    return exp(-tau);
}

// Optical depth of the view ray: height fog + homogeneous distance fog +
// Rayleigh/Mie extinction. Returns the per-channel tau; the caller takes
// exp(-tau) once.
vec3 atmosphereViewOpticalDepth(vec3 origin, vec3 dir, float distance) {
    float L = max(distance, 0.0);
    // Exponential height fog (participating medium, carries the in-scatter).
    float hFog = atmosphereRayIntegral(origin.y, dir.y, L,
                                       sky.fogReferenceAltitude,
                                       sky.fogHeightFalloff);
    float tauFog = max(sky.fogDensity, 0.0) * hFog;
    // Homogeneous distance fog: an altitude-independent extinction that hazes
    // with travelled distance even where the height profile is thin.
    float tauDist = max(sky.fogDistanceDensity, 0.0) * min(L, max(sky.fogMaxDistance, 0.0));
    // Atmospheric scattering extinction through the same layer.
    float hAtm = atmosphereRayIntegral(origin.y, dir.y, min(L, max(sky.fogMaxDistance, 0.0)),
                                       0.0, 1.0 / max(sky.atmosphereHeight, 1.0));
    vec3 tauScatter = (sky.scatterRayleigh + sky.scatterMie) * hAtm;
    float cappedL = min(L, max(sky.fogMaxDistance, 0.0));
    float hOzone = atmosphereRayIntegral(origin.y, dir.y, cappedL,
                                         25000.0, 1.0 / 15000.0);
    vec3 ozoneCoeff = vec3(0.65, 1.0, 0.30) * (1.4e-6 * max(sky.atmosphereModel.y, 0.0));
    vec3 tau = vec3(tauFog + tauDist) + tauScatter + ozoneCoeff * hOzone;
    // Phase 6 humidity / wet-surface mist: dynamic weather evolution feedback
    // (surface wetness + humidity/storm/front fields) raises low-lying mist
    // and reduces visibility after rain; disabled unless evolution is active.
    if (sky.cloudDynamicsA.x > 0.5) {
        float humidity = clamp(sky.cloudDynamicsA.z, 0.0, 1.0);
        float wetness = clamp(sky.atmosphereOptics.z, 0.0, 1.0);
        vec2 wkm = origin.xz * 0.001;
        vec2 fdir = vec2(sky.cloudDynamicsD.x, sky.cloudDynamicsD.y);
        float fl = max(length(fdir), 1.0e-4);
        fdir /= fl;
        float fDist = dot(wkm, fdir) - sky.cloudDynamicsD.z;
        float fWidth = max(sky.cloudDynamicsD.w, 10.0);
        float frontBand = clamp(sky.cloudDynamicsE.x, 0.0, 1.0) *
                          exp(-(fDist / fWidth) * (fDist / fWidth));
        vec2 sDelta = wkm - vec2(sky.cloudDynamicsE.y, sky.cloudDynamicsE.z);
        float sRadius = max(sky.cloudDynamicsE.w, 20.0);
        float storm = clamp(sky.cloudDynamicsC.z, 0.0, 1.0) *
                      exp(-dot(sDelta, sDelta) / (sRadius * sRadius));
        float humFactor = clamp(humidity + 0.20 * frontBand + 0.20 * storm,
                                0.0, 1.3);
        float mistBase = (0.000018 + 0.00015 * wetness * wetness) *
                         (0.35 + 0.65 * humFactor) *
                         (1.0 + 0.35 * frontBand + 0.45 * storm);
        float cappedMist = min(L, max(sky.fogMaxDistance, 0.0));
        float mistH = atmosphereRayIntegral(origin.y, dir.y, cappedMist, 0.0,
                                            1.0 / 120.0);
        float visKm = max(sky.cloudDynamicsF.w, 0.5);
        float visScale = 1.0 + 1.5 * clamp(1.0 - visKm / 30.0, 0.0, 1.0);
        tau += vec3(mistBase * mistH * visScale);
    }
    // Planet-scale meteorological visibility haze (Phase 4): coherent with the
    // sky/horizon transmittance model while local-world mode stays untouched.
    if (sky.atmospherePlanet.x >= 0.5) {
        float visKm = max(sky.atmosphereOptics.y, 0.5);
        float hazeExt = 0.09 * 3.912 / (visKm * 1000.0);
        tau += vec3(hazeExt * min(L, max(sky.fogMaxDistance, 0.0)));
    }
    return clamp(tau, vec3(0.0), vec3(ATMOSPHERE_MAX_OPTICAL_DEPTH));
}

// Rayleigh phase function (normalised to integrate to 1 over the sphere).
float atmosphereRayleighPhase(float mu) {
    return (3.0 / (16.0 * 3.14159265358979)) * (1.0 + mu * mu);
}

// Henyey-Greenstein phase, normalised over the sphere: g = 0 gives the
// isotropic 1/(4pi) and the integral over all directions is exactly 1 (the
// mathematical test asserts this numerically). NOTE: the pre-existing cloud
// phase (Clouds.glsl::cloudPhaseHG) uses an artistic 1/4 scale instead; this
// one is the physical form so the Rayleigh:Mie ratio is meaningful.
// The denominator is floored: g is clamped and mu is in [-1, 1], so the floor
// is unreachable in practice and kept for numerical safety.
const float ATMOSPHERE_INV_FOUR_PI = 0.07957747154594767; // 1/(4*pi)

float atmosphereMiePhase(float mu, float g) {
    float gg = clamp(g, -0.95, 0.95);
    float g2 = gg * gg;
    float denom = pow(max(1.0 + g2 - 2.0 * gg * mu, 1.0e-4), 1.5);
    return (1.0 - g2) / max(denom, 1.0e-4) * ATMOSPHERE_INV_FOUR_PI;
}

// Chromatic single-scatter tint for a view ray: the Rayleigh/Mie mixture
// weighted by their phase functions and the sun transmittance, re-normalised
// to unit luminance. Multiplying by the local sky luminance in
// atmosphereInscatter keeps the aerial perspective inside the sky's exposure
// range while preserving the sun-elevation colour shift.
vec3 atmosphereScatterChromaticity(vec3 rayDir, vec3 sunDir, vec3 origin) {
    float mu = clamp(dot(rayDir, sunDir), -1.0, 1.0);
    float phaseR = atmosphereRayleighPhase(mu);
    float phaseM = atmosphereMiePhase(mu, sky.scatterMieG);
    vec3 betaR = max(sky.scatterRayleigh, vec3(0.0));
    vec3 betaM = max(sky.scatterMie, vec3(0.0));
    vec3 betaSum = betaR + betaM;
    // Mixture of the two phase functions weighted by their coefficients.
    vec3 phase = (betaR * phaseR + betaM * phaseM) / max(betaSum, vec3(1.0e-9));
    // Sun colour reaching the scattering event (reddens at low elevation).
    vec3 sunT = atmosphereSunTransmittance(origin, sunDir);
    vec3 chroma = phase * sunT;
    float l = dot(chroma, ATMOSPHERE_LUMA);
    // Degenerate (sun below the horizon): fall back to the sky, no tint.
    if (!(l > 1.0e-9)) return vec3(0.0);
    return chroma / l;
}

// Lunar single-scatter contribution to atmospheric radiance. Reuses the same
// Rayleigh/Mie phase mixture and coefficients as sunlight, but scales by the
// derived lunar radiance (which already carries phase, distance, atmospheric
// transmittance and Moonlight settings). Disabled/New Moon/Below-horizon states
// produce zero via sky.moonLightColor.w. This is not a constant night-sky lift:
// the phase lobe concentrates near the Moon direction and the Moon sets the
// scale. `sky.atmosphereEnabled` gates it with the rest of the scattering.
vec3 atmosphereLunarScatter(vec3 rayDir) {
    if (sky.atmosphereEnabled == 0u || sky.moonLightColor.w < 0.5) return vec3(0.0);
    vec3 moonCol = max(sky.moonLightColor.rgb, vec3(0.0));
    if (dot(moonCol, ATMOSPHERE_LUMA) <= 1.0e-7) return vec3(0.0);
    vec3 moonDir = normalize(sky.moonDirection);
    float mu = clamp(dot(normalize(rayDir), moonDir), -1.0, 1.0);
    vec3 betaR = max(sky.scatterRayleigh, vec3(0.0));
    vec3 betaM = max(sky.scatterMie, vec3(0.0));
    vec3 betaSum = betaR + betaM;
    if (dot(betaSum, vec3(1.0)) <= 1.0e-12) return vec3(0.0);
    vec3 phase = (betaR * atmosphereRayleighPhase(mu) +
                  betaM * atmosphereMiePhase(mu, sky.scatterMieG)) /
                 max(betaSum, vec3(1.0e-9));
    // Phase functions are normalised to 1/(4*pi); renormalise the isotropic
    // lobe to 1 and keep the moonlit haze subtle in the existing exposure.
    return moonCol * phase * (4.0 * 3.14159265358979) * 0.02;
}

// In-scattered radiance along a view ray.
//
// Two physically motivated terms, both expressed as radiance:
//   ambient = sky radiance in this direction, optionally pulled toward the
//             authored fog tint. This is the multiple-scattered sky dome
//             light that fills the haze; it is NOT cloud-shadowed (ambient
//             illumination must stay independent of a passing cloud).
//   sun     = single-scattered sunlight: the Rayleigh/Mie chromaticity of the
//             view direction times the sun transmittance, scaled by
//             `sunScatterIntensity` and gated by the cloud sun transmittance.
//             Cloud gaps therefore light up the haze; clouds remove only this
//             term, never the ambient one.
//
// `scatterStrength` blends the whole physical result with the raw sky
// radiance: 0 = the fog is invisible against the sky (pre-atmosphere look),
// 1 = full physical tint. Both terms are scaled to the local sky luminance,
// which keeps fog and sky in one exposure range and removes the horizon seam
// without a hand-matched fog colour.
vec3 atmosphereInscatter(vec3 rayDir, vec3 sunDir, vec3 origin, vec3 skyRadiance,
                         float cloudTransmittance, float dayFactor) {
    float lSky = max(dot(max(skyRadiance, vec3(0.0)), ATMOSPHERE_LUMA), 1.0e-5);
    vec3 chroma = atmosphereScatterChromaticity(rayDir, sunDir, origin);

    vec3 ambient = mix(skyRadiance, sky.fogColor * lSky,
                       clamp(sky.sunScatterAmbient, 0.0, 1.0));
    vec3 sun = chroma * lSky * max(sky.sunScatterIntensity, 0.0)
             * clamp(cloudTransmittance, 0.0, 1.0) * max(dayFactor, 0.0);
    // Moonlight single scatter joins the physical in-scatter at night/twilight
    // (scaled by the derived lunar radiance; zero for new/disabled/below Moon).
    vec3 lunar = atmosphereLunarScatter(rayDir) *
                 (1.0 - clamp(dayFactor, 0.0, 1.0));

    float blend = clamp(sky.scatterStrength, 0.0, 1.0);
    vec3 inScatter = mix(skyRadiance, ambient + sun + lunar, blend);
    if (any(isnan(inScatter)) || any(isinf(inScatter))) return skyRadiance;
    return max(inScatter, vec3(0.0));
}

// ── Public entry point ──────────────────────────────────────────────────────

// Aerial perspective for one view ray.
//   color        : surface radiance at `distance` (ignored for sky rays)
//   origin       : camera world position
//   dir          : normalised view direction
//   distance     : world-space distance to the surface (or the far plane)
//   skyRadiance  : sky radiance along the same direction (the background)
//   sunDir       : unit vector TOWARD the sun
//   cloudTrans   : cloud sun transmittance integrated along the fog ray
//   dayFactor    : 0 at night, 1 in full day
//   noiseFactor  : heterogeneous-medium multiplier on the optical depth
//                  (1 = homogeneous; used by the optional fog noise)
//
// Returns color * T + inScatter * (1 - T), clamped finite. With the master
// gate off it returns `color` unchanged, so every call site is a no-op when
// the feature is disabled (baseline renderer parity).
vec3 applyAtmosphere(vec3 color, vec3 origin, vec3 dir, float distance,
                     vec3 skyRadiance, vec3 sunDir, float cloudTrans,
                     float dayFactor, float noiseFactor) {
    if (sky.atmosphereEnabled == 0u) return color;
    float L = clamp(distance, 0.0, max(sky.fogMaxDistance, 1.0));
    vec3 tau = atmosphereViewOpticalDepth(origin, dir, L)
             * clamp(noiseFactor, 0.2, 2.0);
    vec3 transmittance = exp(-tau);
    vec3 inScatter = atmosphereInscatter(dir, normalize(sunDir), origin,
                                         skyRadiance, clamp(cloudTrans, 0.0, 1.0),
                                         dayFactor);
    vec3 result = color * transmittance + inScatter * (vec3(1.0) - transmittance);
    if (any(isnan(result)) || any(isinf(result))) return color;
    return max(result, vec3(0.0));
}

// Transmittance alone, for shaders that composite in-scatter themselves
// (water, volumetric probes) and for the debug views.
vec3 atmosphereTransmittance(vec3 origin, vec3 dir, float distance) {
    if (sky.atmosphereEnabled == 0u) return vec3(1.0);
    float L = clamp(distance, 0.0, max(sky.fogMaxDistance, 1.0));
    return exp(-atmosphereViewOpticalDepth(origin, dir, L));
}

// Density at a world point (1/m, height profile only, no noise). Used by the
// volumetric probe and the debug view.
float atmosphereDensityAt(vec3 p) {
    float d = max(sky.fogDensity, 0.0)
            * exp(clamp(-sky.fogHeightFalloff * (p.y - sky.fogReferenceAltitude),
                        -60.0, 60.0));
    if (!(d >= 0.0) || isinf(d)) return 0.0;
    return d;
}

#endif // ATMOSPHERE_GLSL
