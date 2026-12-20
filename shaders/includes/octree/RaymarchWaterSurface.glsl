#ifndef OCTREE_RAYMARCH_WATER_SURFACE_GLSL
#define OCTREE_RAYMARCH_WATER_SURFACE_GLSL

// Ray-marched water surface wave operation.
#include "RaymarchPrelude.glsl"
#include "../../includes/weather/Gerstner.glsl"
#include "../../includes/weather/WaterFoam.glsl"
#include "../../includes/weather/WindField.glsl"

// ── Ray-marched water surface waves ───────────────────────────────────────
// The SDF water surface is flat, so the raster water's animated swell is
// recovered per pixel exactly like its fragment normal: the shared fBm wind
// field sets the propagation direction and the saturating wind-sea amplitude,
// and the analytic Gerstner gradient tilts the SDF normal. The same sample
// returns the vertical wave height so the reflection/refraction origins ride
// the moving surface.
struct RmWaterSurface {
    vec3 normal;  // wave-perturbed interface normal
    float height; // vertical displacement along the flat SDF normal (m)
    float crest;  // normalised Gerstner crest profile (wf.swell, [-1,1])
    float slope;  // normalised Gerstner crest slope (wf.swellSlope)
};

RmWaterSurface rmWaterSurface(WaterParamsNamed wp, vec3 p, vec3 N, float detail,
                               vec2 dPosdx, vec2 dPosdy) {
    RmWaterSurface s;
    s.normal = N;
    s.height = 0.0;
    s.crest = 0.0;
    s.slope = 0.0;

    // Shared animation clock (SkyUniform::windTime is the live main clock,
    // advanced every frame even when the raster water pass is skipped).
    float t = sky.windTime;
    vec3 w = windSVF(p, t);
    vec2 windXZ = w.xz;
    float windSpeed = length(windXZ);
    // Propagation direction: the live wind; the authored angle is only the
    // still-air fallback (same rule as waterWindWave() in WaterTese.glsl).
    vec2 dir = (windSpeed > 1e-4) ? windXZ / windSpeed
                                  : normalize(wp.waveDirection + vec2(1e-5, 0.0));

    // The raster surface applies the per-pixel FBM ripple normal independently
    // of the Gerstner swell (sub-tessellation detail), so the ray-marched
    // surface does the same. Without it a hit with waves off falls back to the
    // perfectly flat SDF normal and reads as flat shading.
    if (!wp.enableWaves || wp.bumpAmplitude <= 0.0) {
        s.normal = waterRippleNormal(N, N, p, dir, t, wp, detail);
        return s;
    }

    // Saturating wind response: calm air leaves nearly flat water, strong wind
    // builds the authored sea. response = 0 keeps the height constant.
    float ref = max(wp.windWaveReference, 0.5);
    float windNorm = 1.0 - exp(-max(windSpeed, 0.0) / ref);
    float ampScale = mix(1.0, windNorm, clamp(wp.windWaveResponse, 0.0, 1.0));

    // Deep-water sentinel: the SDF layer does not store a column depth here.
    // Using the shore fade would flatten the whole lake; the waterline case is
    // already handled by the near-zero water thickness at the shore.
    WaterWaveField wf = waterWaveField(p, t, -1.0,
        wp.bumpAmplitude * ampScale, dir, wp, false, 3,
        dPosdx, dPosdy);
    if (wf.calmMask <= 0.0) {
        s.normal = waterRippleNormal(N, N, p, dir, t, wp, detail);
        return s;
    }

    vec3 up = abs(N.y) < 0.999 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 T = normalize(cross(up, N));
    vec3 B = cross(N, T);
    vec3 n = normalize(N - dot(wf.grad, T) * T - dot(wf.grad, B) * B);
    if (!(dot(n, n) > 0.25)) n = N;
    if (dot(n, N) < 0.0) n = -n;
    s.normal = waterRippleNormal(n, N, p, dir, t, wp, detail);
    s.height = wf.height;
    s.crest = wf.swell;
    s.slope = wf.swellSlope;
    return s;
}

#endif // RAYMARCHWATERSURFACE_GLSL
