// ── Adaptive bounded-medium integration (post composite) ───────────────────
//
// Shared bounded-medium integrator layered on the existing weather model
// (Atmosphere.glsl analytic extinction + clouds' cloudSunTransmittanceLite
// projection). It does NOT introduce a second terrain traversal or a new
// medium representation: each segment evaluates the same closed-form profile
// on a sub-interval and composites it front-to-back with the same in-scatter
// and phase model as applyAtmosphere().
//
// Performance contract:
//   * the view-path cumulative optical depth has a closed form and is shared
//     by boundary placement and segment weighting; the old O(N^2) 5-step
//     bisection per boundary is replaced by one analytic height-fog inverse
//     plus one Newton correction per boundary;
//   * scattering chromaticity, sun transmittance, ambient and lunar terms are
//     evaluated once per pixel rather than once per segment;
//   * a homogeneous medium (no fog noise and no cloud-shadow quadrature)
//     takes an O(1) analytic fast path with the same result as applyAtmosphere.
//
// Enabled by unified ray transport bit 1 (UniformObject::rayTransport.x).
// Segment count is derived from the total optical depth and the existing
// volumetric cloud-shadow step setting, then bounded by the runtime medium
// budget [2, 16]. Segment boundaries are placed at equal scalar optical-depth
// quantiles, so dense low-altitude fog receives more samples than thin
// high-altitude air. The loop terminates early once the remaining transmittance
// is below the configured contribution epsilon.

#ifndef MEDIUM_INTEGRATION_GLSL
#define MEDIUM_INTEGRATION_GLSL

const uint RM_MEDIUM_ADAPTIVE_FLAG = 2u;

// Cumulative analytic optical depth along [0, t] (clamped to fogMaxDistance),
// using the same height fog, homogeneous distance fog and Rayleigh/Mie
// profiles as atmosphereViewOpticalDepth()/applyAtmosphere().
vec3 rmMediumCumulativeTau(vec3 origin, vec3 dir, float t) {
    float L = clamp(t, 0.0, max(sky.fogMaxDistance, 1.0));
    if (L <= 0.0) return vec3(0.0);
    float hFog = atmosphereRayIntegral(origin.y, dir.y, L,
                                       sky.fogReferenceAltitude,
                                       sky.fogHeightFalloff);
    float tauFog = max(sky.fogDensity, 0.0) * hFog;
    float tauDist = max(sky.fogDistanceDensity, 0.0) * L;
    float hAtm = atmosphereRayIntegral(origin.y, dir.y, L, 0.0,
                                       1.0 / max(sky.atmosphereHeight, 1.0));
    vec3 tauScatter = (max(sky.scatterRayleigh, vec3(0.0)) +
                       max(sky.scatterMie, vec3(0.0))) * hAtm;
    vec3 tau = vec3(tauFog + tauDist) + tauScatter;
    if (any(isnan(tau)) || any(isinf(tau))) return vec3(1.0e6);
    return clamp(tau, vec3(0.0), vec3(1.0e6));
}

// Optical depth of one ray sub-interval [ta, tb]. Kept as the public
// segment helper; the integrator itself reuses the cumulative values so each
// boundary costs a single cumulative evaluation.
vec3 rmMediumSegmentTau(vec3 origin, vec3 dir, float ta, float tb) {
    if (!(tb > ta)) return vec3(0.0);
    vec3 tau = rmMediumCumulativeTau(origin, dir, tb) -
               rmMediumCumulativeTau(origin, dir, ta);
    return clamp(tau, vec3(0.0), vec3(ATMOSPHERE_MAX_OPTICAL_DEPTH));
}

float rmMediumCumulativeTauScalar(vec3 origin, vec3 dir, float t) {
    return dot(rmMediumCumulativeTau(origin, dir, t), ATMOSPHERE_LUMA);
}

// d(scalar optical depth)/dt: the local extinction coefficient, used for a
// single Newton correction of an analytic optical-depth boundary estimate.
float rmMediumDensityScalar(vec3 origin, vec3 dir, float t) {
    vec3 p = origin + dir * t;
    float f = max(sky.fogHeightFalloff, 0.0);
    float fogDensity = max(sky.fogDensity, 0.0) *
        exp(clamp(-f * (p.y - sky.fogReferenceAltitude), -60.0, 60.0));
    float distDensity = max(sky.fogDistanceDensity, 0.0);
    float invH = 1.0 / max(sky.atmosphereHeight, 1.0);
    float atmDensity = exp(clamp(-p.y * invH, -60.0, 60.0));
    vec3 beta = max(sky.scatterRayleigh, vec3(0.0)) +
                max(sky.scatterMie, vec3(0.0));
    return max(dot(vec3(fogDensity + distDensity) + beta * atmDensity,
                   ATMOSPHERE_LUMA), 0.0);
}

// Place one equal-optical-depth boundary at targetScalar in [tPrev, L].
// The height-fog closed form gives the initial guess; one Newton correction
// using the actual cumulative profile makes it robust when distance fog or
// atmospheric scattering dominate. A degenerate/saturated layer falls back to
// linear interpolation in the remaining interval.
float rmMediumBoundaryT(vec3 origin, vec3 dir, float targetScalar,
                        float tPrev, float L, float totalScalar) {
    if (targetScalar <= 0.0) return 0.0;
    if (targetScalar >= totalScalar || !(totalScalar > 1.0e-8)) return L;
    float guess = L * (targetScalar / max(totalScalar, 1.0e-6));
    float f = max(sky.fogHeightFalloff, 0.0);
    float density0 = max(sky.fogDensity, 0.0) *
        exp(clamp(-f * (origin.y - sky.fogReferenceAltitude), -60.0, 60.0));
    if (density0 > 1.0e-9) {
        float k = f * dir.y;
        if (abs(k) > 1.0e-6) {
            float ratio = targetScalar * k / density0;
            if (ratio > -1.0e6 && ratio < 1.0) {
                float tH = -log(max(1.0 - ratio, 1.0e-30)) / k;
                if (tH > 0.0 && !isnan(tH) && !isinf(tH)) guess = tH;
            }
        } else {
            float tH = targetScalar / density0;
            if (tH > 0.0 && !isnan(tH) && !isinf(tH)) guess = tH;
        }
    }
    guess = clamp(guess, tPrev, L);
    float tauGuess = rmMediumCumulativeTauScalar(origin, dir, guess);
    float density = rmMediumDensityScalar(origin, dir, guess);
    if (density > 1.0e-9) {
        float next = guess - (tauGuess - targetScalar) / density;
        if (next > tPrev && next < L && !isnan(next) && !isinf(next)) guess = next;
    }
    return clamp(guess, tPrev, L);
}

// Front-to-back adaptive atmosphere integration over [0, distance].
// `color` is the surface radiance at distance; the return value is the
// composited radiance. usedStepsOut / transScalarOut feed the optional
// Transport Medium debug view. The `budget` argument is a clamped runtime
// value (UniformObject::rayTransport.y, [2, 16]).
vec3 rmIntegrateAtmosphereAdaptive(vec3 color, vec3 origin, vec3 dir,
                                   float distance, vec3 skyRadiance,
                                   vec3 sunDir, float dayFactor,
                                   float budget, float contributionEps,
                                   out float usedStepsOut,
                                   out float transScalarOut) {
    usedStepsOut = 0.0;
    transScalarOut = 1.0;
    if (sky.atmosphereEnabled == 0u) return color;
    float L = clamp(distance, 0.0, max(sky.fogMaxDistance, 1.0));
    if (!(L > 0.0)) return color;
    sunDir = normalize(sunDir);
    const float budgetClamped = clamp(budget, 2.0, 16.0);

    vec3 tauTotal = rmMediumCumulativeTau(origin, dir, L);
    float totalScalar = dot(tauTotal, ATMOSPHERE_LUMA);
    const bool cloudShadows = sky.volumetricShadowSteps >= 0.5 &&
        sky.cloudsEnabled != 0u && sky.shadowStrength > 0.001;
    float noiseStrength = clamp(sky.fogNoiseStrength, 0.0, 0.8);

    // Scattering terms are constant along the ray in the reference model
    // (applyAtmosphere evaluates chromaticity/sun transmittance once at the
    // ray origin); evaluate them once per pixel instead of once per segment.
    float lSky = max(dot(max(skyRadiance, vec3(0.0)), ATMOSPHERE_LUMA), 1.0e-5);
    vec3 chroma = atmosphereScatterChromaticity(dir, sunDir, origin);
    vec3 ambient = mix(skyRadiance, sky.fogColor * lSky,
                       clamp(sky.sunScatterAmbient, 0.0, 1.0));
    vec3 lunar = atmosphereLunarScatter(dir) *
                 (1.0 - clamp(dayFactor, 0.0, 1.0));
    float blend = clamp(sky.scatterStrength, 0.0, 1.0);
    vec3 baseInscatter = mix(skyRadiance, ambient + lunar, blend);
    vec3 sunFactor = chroma * lSky * max(sky.sunScatterIntensity, 0.0) *
                     max(dayFactor, 0.0) * blend;

    // Homogeneous medium: the analytic closed form is exact and identical to
    // applyAtmosphere(); no segmentation or cloud quadrature is needed.
    if (!cloudShadows && noiseStrength <= 0.001) {
        vec3 transmittance = exp(-tauTotal);
        vec3 inScatter = baseInscatter + sunFactor;
        vec3 result = color * transmittance +
                      inScatter * (vec3(1.0) - transmittance);
        if (any(isnan(result)) || any(isinf(result))) return color;
        usedStepsOut = 1.0;
        transScalarOut = clamp(dot(transmittance, ATMOSPHERE_LUMA), 0.0, 1.0);
        return max(result, vec3(0.0));
    }

    float minSegments = cloudShadows
        ? clamp(sky.volumetricShadowSteps, 1.0, budgetClamped) : 1.0;
    // Adaptive density: more segments when optical depth is high; fewer in
    // thin high-altitude air.
    float adaptiveSegments = ceil(max(1.0, max(totalScalar * 2.0, minSegments)));
    int segments = int(clamp(adaptiveSegments, 1.0, budgetClamped));

    vec3 T = vec3(1.0);
    vec3 accum = vec3(0.0);
    float tPrev = 0.0;
    vec3 tauPrev = vec3(0.0);
    for (int i = 0; i < 16; ++i) {
        if (i >= segments) break;
        float tCur = L;
        vec3 tauCur = tauTotal;
        if (i + 1 < segments) {
            float target = totalScalar * (float(i + 1) / float(segments));
            tCur = rmMediumBoundaryT(origin, dir, target, tPrev, L,
                                     totalScalar);
            tauCur = rmMediumCumulativeTau(origin, dir, tCur);
        }
        float dt = max(tCur - tPrev, 0.0);
        if (dt <= 0.0) {
            tPrev = tCur;
            tauPrev = tauCur;
            continue;
        }
        vec3 tauSeg = max(tauCur - tauPrev, vec3(0.0));
        vec3 pMid = origin + dir * (0.5 * (tPrev + tCur));
        if (noiseStrength > 0.001) {
            float n = sdfNoise(pMid * (1.0 / 900.0));
            float noiseF = clamp(1.0 + (n * 2.0 - 1.0) * noiseStrength,
                                 0.2, 2.0);
            tauSeg *= noiseF;
        }
        float cloudT = cloudShadows
            ? cloudSunTransmittanceLite(pMid, sunDir) : 1.0;
        vec3 segT = exp(-tauSeg);
        vec3 inScatter = baseInscatter + sunFactor * cloudT;
        accum += T * (vec3(1.0) - segT) * inScatter;
        T *= segT;
        tPrev = tCur;
        tauPrev = tauCur;
        usedStepsOut += 1.0;
        if (max(max(T.r, T.g), T.b) <= contributionEps) break;
        if (tCur >= L) break;
    }
    if (tPrev < L && max(max(T.r, T.g), T.b) > contributionEps) {
        // Safety tail if early termination/quantile clamping left a residual
        // interval; its optical depth is the remaining cumulative difference.
        vec3 tauSeg = max(tauTotal - tauPrev, vec3(0.0));
        vec3 pMid = origin + dir * (0.5 * (tPrev + L));
        if (noiseStrength > 0.001) {
            float n = sdfNoise(pMid * (1.0 / 900.0));
            tauSeg *= clamp(1.0 + (n * 2.0 - 1.0) * noiseStrength, 0.2, 2.0);
        }
        float cloudT = cloudShadows
            ? cloudSunTransmittanceLite(pMid, sunDir) : 1.0;
        vec3 segT = exp(-tauSeg);
        vec3 inScatter = baseInscatter + sunFactor * cloudT;
        accum += T * (vec3(1.0) - segT) * inScatter;
        T *= segT;
        usedStepsOut += 1.0;
    }
    vec3 result = color * T + accum;
    if (any(isnan(result)) || any(isinf(result))) {
        transScalarOut = 1.0;
        return color;
    }
    transScalarOut = clamp(dot(T, ATMOSPHERE_LUMA), 0.0, 1.0);
    return max(result, vec3(0.0));
}

#endif // MEDIUM_INTEGRATION_GLSL
