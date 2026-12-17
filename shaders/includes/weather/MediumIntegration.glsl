// ── Adaptive bounded-medium integration (post composite) ───────────────────
//
// Shared bounded-medium integrator layered on the existing weather model
// (Atmosphere.glsl analytic extinction + clouds' cloudSunTransmittanceLite
// projection). It does NOT introduce a second terrain traversal or a new
// medium representation: each segment evaluates the same closed-form profile
// on a sub-interval and composites it front-to-back with the same in-scatter
// and phase model as applyAtmosphere().
//
// Enabled by unified ray transport bit 1 (UniformObject::rayTransport.x).
// Segment count is derived from the total optical depth and the existing
// volumetric cloud-shadow step setting, then bounded by the runtime medium
// budget [2, 16]. Segment boundaries are placed at equal optical-depth
// quantiles of the analytic profile, so dense low-altitude fog receives more
// samples than thin high-altitude air. The loop terminates early once the
// remaining transmittance is below the configured contribution epsilon.

#ifndef MEDIUM_INTEGRATION_GLSL
#define MEDIUM_INTEGRATION_GLSL

const uint RM_MEDIUM_ADAPTIVE_FLAG = 2u;

// Optical depth of one ray sub-interval [ta, tb] using the canonical
// Atmosphere.glsl height/distance/scattering profiles. The caller keeps tb
// within fogMaxDistance, matching applyAtmosphere's distance clamp.
vec3 rmMediumSegmentTau(vec3 origin, vec3 dir, float ta, float tb) {
    float dt = max(tb - ta, 0.0);
    if (dt <= 0.0) return vec3(0.0);
    vec3 p0 = origin + dir * ta;
    float hFog = atmosphereRayIntegral(p0.y, dir.y, dt,
                                       sky.fogReferenceAltitude,
                                       sky.fogHeightFalloff);
    float tauFog = max(sky.fogDensity, 0.0) * hFog;
    float tauDist = max(sky.fogDistanceDensity, 0.0) * dt;
    float hAtm = atmosphereRayIntegral(p0.y, dir.y, dt, 0.0,
                                       1.0 / max(sky.atmosphereHeight, 1.0));
    vec3 tauScatter = (sky.scatterRayleigh + sky.scatterMie) * hAtm;
    float tau = tauFog + tauDist;
    return clamp(vec3(tau) + tauScatter, vec3(0.0),
                 vec3(ATMOSPHERE_MAX_OPTICAL_DEPTH));
}

float rmMediumCumulativeTauScalar(vec3 origin, vec3 dir, float t) {
    return dot(rmMediumSegmentTau(origin, dir, 0.0, t), ATMOSPHERE_LUMA);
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

    vec3 tauTotal = atmosphereViewOpticalDepth(origin, dir, L);
    float tauScalar = dot(tauTotal, ATMOSPHERE_LUMA);
    const bool cloudShadows = sky.volumetricShadowSteps >= 0.5 &&
        sky.cloudsEnabled != 0u && sky.shadowStrength > 0.001;
    float minSegments = cloudShadows
        ? clamp(sky.volumetricShadowSteps, 1.0, budgetClamped) : 1.0;
    // Adaptive density: more segments when optical depth varies significantly
    // (high tau / long atmospheric segment), fewer in thin high-altitude air.
    float adaptiveSegments = ceil(max(1.0, max(tauScalar * 2.0, minSegments)));
    int segments = int(clamp(adaptiveSegments, 1.0, budgetClamped));

    float totalScalar = rmMediumCumulativeTauScalar(origin, dir, L);
    float noiseStrength = clamp(sky.fogNoiseStrength, 0.0, 0.8);
    vec3 T = vec3(1.0);
    vec3 accum = vec3(0.0);
    float tPrev = 0.0;
    for (int i = 0; i < 16; ++i) {
        if (i >= segments) break;
        float tCur = L;
        if (i + 1 < segments && totalScalar > 1.0e-5) {
            float target = totalScalar * (float(i + 1) / float(segments));
            float lo = tPrev;
            float hi = L;
            // 5 bisection steps resolve the quantile far below a pixel.
            for (int b = 0; b < 5; ++b) {
                float mid = 0.5 * (lo + hi);
                if (rmMediumCumulativeTauScalar(origin, dir, mid) < target)
                    lo = mid;
                else
                    hi = mid;
            }
            tCur = 0.5 * (lo + hi);
            if (!(tCur > tPrev)) tCur = tPrev;
        }
        float dt = max(tCur - tPrev, 0.0);
        if (dt <= 0.0) {
            tPrev = tCur;
            continue;
        }
        vec3 pMid = origin + dir * (0.5 * (tPrev + tCur));
        vec3 tauSeg = rmMediumSegmentTau(origin, dir, tPrev, tCur);
        float noiseF = 1.0;
        if (noiseStrength > 0.001) {
            float n = sdfNoise(pMid * (1.0 / 900.0));
            noiseF = 1.0 + (n * 2.0 - 1.0) * noiseStrength;
        }
        tauSeg *= clamp(noiseF, 0.2, 2.0);
        float cloudT = 1.0;
        if (cloudShadows) cloudT = cloudSunTransmittanceLite(pMid, sunDir);
        vec3 segT = exp(-tauSeg);
        vec3 inScatter = atmosphereInscatter(dir, sunDir, pMid, skyRadiance,
                                             cloudT, dayFactor);
        accum += T * (vec3(1.0) - segT) * inScatter;
        T *= segT;
        tPrev = tCur;
        usedStepsOut += 1.0;
        if (max(max(T.r, T.g), T.b) <= contributionEps) break;
        if (tCur >= L) break;
    }
    if (tPrev < L && max(max(T.r, T.g), T.b) > contributionEps) {
        // Safety tail if a degenerate quantile left a residual interval.
        vec3 tauSeg = rmMediumSegmentTau(origin, dir, tPrev, L);
        vec3 pMid = origin + dir * (0.5 * (tPrev + L));
        float cloudT = cloudShadows
            ? cloudSunTransmittanceLite(pMid, sunDir) : 1.0;
        vec3 segT = exp(-tauSeg);
        vec3 inScatter = atmosphereInscatter(dir, sunDir, pMid, skyRadiance,
                                             cloudT, dayFactor);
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
