#ifndef OCTREE_RAYMARCH_WATER_SURFACE_GLSL
#define OCTREE_RAYMARCH_WATER_SURFACE_GLSL

// Ray-marched water surface: analytic spectral wave field, shoreline physics,
// flow environments, rain/wind coupling and ray-displaced re-intersection.
#include "RaymarchPrelude.glsl"
#include "../../includes/weather/Gerstner.glsl"
#include "../../includes/weather/WaterFoam.glsl"
#include "../../includes/weather/WindField.glsl"
#include "../../includes/weather/WaterShoreline.glsl"
#include "../../includes/weather/WaterOptics.glsl"
#include "../../includes/weather/WaterEnvironment.glsl"

struct RmWaterSurface {
    vec3 normal;     // wave-perturbed interface normal (geometric + detail)
    float height;    // vertical displacement along the flat SDF normal (m)
    float crest;     // normalised dominant crest profile (wf.swell, [-1,1])
    float slope;     // normalised dominant crest slope (wf.swellSlope)
    // Overhaul diagnostics / downstream consumers.
    float breaking;  // 0..1 breaking/whitewater release from shoreline physics
    float foam;      // 0..1 raw whitecap/breaking/flow foam probability
    float flowFoam;  // 0..1 steep waterfall/rapids flow foam
    vec2 disp;       // Gerstner horizontal surface displacement (world XZ)
};

// Internal implementation. `rd` is the unit camera ray (p = ro + rd * tHit);
// `depth` is measured water depth (< 0 = deep/unknown sentinel); when
// `rayDisplace` is true the analytic displaced interface is re-intersected
// along the camera ray (bounded fixed-point solve, no extra traversal).
RmWaterSurface rmWaterSurfaceInternal(WaterParamsNamed wp, vec3 p, vec3 N,
                                      float detail, vec2 dPosdx, vec2 dPosdy,
                                      vec3 rd, float tHit, float depth,
                                      bool rayDisplace, out vec3 displacedPos) {
    RmWaterSurface s;
    vec3 baseN = normalize(N);
    s.normal = baseN;
    s.height = 0.0;
    s.crest = 0.0;
    s.slope = 0.0;
    s.breaking = 0.0;
    s.foam = 0.0;
    s.flowFoam = 0.0;
    s.disp = vec2(0.0);
    displacedPos = p;

    float time = sky.windTime;
    WaterEnvironment env = waterEnvironmentSample(wp, p, time);
    float authoredAmp = max(wp.waveAmplitudeMeters, 0.0);
    if (authoredAmp <= 0.0) authoredAmp = max(wp.bumpAmplitude, 0.0);

    // Distance LOD: profile wave LOD + legacy tessellation fields now drive
    // the SDF-path surface detail (no geometry tessellation pass exists).
    float detailScale = clamp(detail, 0.0, 1.0);
    int bandBudget = wp.simulationQuality >= 2 ? 4 : 3;
    if (tHit > 0.0) {
        float lodNear = max(wp.waveLodDistance, 1.0);
        float lodFar = max(wp.waveLodFade, lodNear + 1.0);
        float profileDetail = 1.0 - smoothstep(lodNear, lodFar, tHit);
        detailScale = min(detailScale, profileDetail);
        float tessNear = max(wp.tessNearDist, 1.0);
        float tessFar = max(wp.tessFarDist, tessNear + 1.0);
        float tessT = 1.0 - smoothstep(tessNear, tessFar, tHit);
        float levelScale = clamp(mix(wp.tessMinLevel, wp.tessMaxLevel, tessT) /
                                 max(wp.tessMaxLevel, 1.0e-3), 0.15, 1.0);
        detailScale *= mix(1.0, levelScale, wp.tessNoiseInfluence);
        if (detailScale < 0.12) bandBudget = min(bandBudget, 1);
        else if (detailScale < 0.32) bandBudget = min(bandBudget, 2);
        else if (detailScale < 0.65) bandBudget = min(bandBudget, 3);
    }
    bandBudget = clamp(bandBudget, 1, 4);

    // Steep waterfall / rapids sheet: no horizontal swells rotated onto the
    // face; vertical/steep flow streaks and splash foam instead.
    bool steepSheet = abs(baseN.y) < 0.75 &&
                      (wp.flowMode == 3 ||
                       (wp.flowMode == 2 && wp.flowVerticalDrop > 0.5));
    if (steepSheet) {
        vec2 flowGrad = waterFlowChopGradient(wp, p, baseN, time, env);
        vec3 up = abs(baseN.y) < 0.999 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
        vec3 T = normalize(cross(up, baseN));
        vec3 B = cross(baseN, T);
        vec3 gl = vec3(flowGrad.x, 0.0, flowGrad.y);
        vec3 n = normalize(baseN - dot(gl, T) * T - dot(gl, B) * B);
        // Rain/wind roughness on the sheet.
        vec2 rainGrad = waterRainRippleGradient(wp, p, time) * 0.45;
        vec3 rg = vec3(rainGrad.x, 0.0, rainGrad.y);
        n = normalize(n - dot(rg, T) * T - dot(rg, B) * B);
        if (!(dot(n, n) > 0.25)) n = baseN;
        if (dot(n, baseN) < 0.0) n = -n;
        s.normal = n;
        s.flowFoam = waterFlowSheetFoam(wp, p, baseN, time, env);
        s.foam = clamp(max(s.flowFoam, s.foam), 0.0, 1.0);
        displacedPos = p;
        return s;
    }

    bool wavesActive = wp.enableWaves && authoredAmp > 0.0;
    vec3 evalPos = p;
    WaterWaveField wf;
    wf.height = 0.0;
    wf.grad = vec3(0.0);
    wf.foam = 0.0;
    wf.contact = 0.0;
    wf.calmMask = 0.0;
    wf.swell = 0.0;
    wf.swellSlope = 0.0;
    wf.breaking = 0.0;
    wf.steepness = 0.0;
    wf.disp = vec2(0.0);

    if (wavesActive) {
        float amp = authoredAmp * env.waveAmpScale;
        // The wave field receives the shared direction; flow adds current
        // chop separately (estuary/lagoon blend smoothly through flowMix).
        vec2 waveDir = normalize(env.waveDir + vec2(1.0e-5, 0.0));
        wf = waterWaveField(evalPos, time, depth, amp, waveDir, wp, true,
                            bandBudget, dPosdx, dPosdy);

        // Bounded displaced-surface re-intersection along the camera ray.
        // The flat SDF plane still owns traversal/depth; this recovers visible
        // crest geometry for shading/origins without changing the march.
        if (rayDisplace && dot(rd, rd) > 0.5 && abs(baseN.y) > 0.55 &&
            abs(dot(rd, baseN)) > 0.12) {
            float maxDisp = clamp(authoredAmp * env.waveAmpScale * 3.5 + 0.05,
                                  0.05, 12.0);
            float dt = 0.0;
            WaterWaveField probe = wf;
            for (int it = 0; it < 4; ++it) {
                vec3 x = p + rd * dt;
                vec3 base = x - vec3(probe.disp.x, 0.0, probe.disp.y) -
                            baseN * probe.height;
                probe = waterWaveField(base, time, depth, amp, waveDir, wp, true,
                                       bandBudget, dPosdx, dPosdy);
                float dtTarget = clamp(probe.height / dot(rd, baseN),
                                       -maxDisp, maxDisp);
                dt = mix(dt, dtTarget, 0.62);
            }
            evalPos = p + rd * dt;
            displacedPos = evalPos;
            wf = probe;
            // Re-evaluate at the solved base position for the exact normal.
            vec3 x = displacedPos;
            vec3 base = x - vec3(wf.disp.x, 0.0, wf.disp.y) - baseN * wf.height;
            wf = waterWaveField(base, time, depth, amp, waveDir, wp, true,
                                bandBudget, dPosdx, dPosdy);
            evalPos = base;
        }
        s.height = wf.height;
        s.crest = wf.swell;
        s.slope = wf.swellSlope;
        s.breaking = wf.breaking;
        s.foam = wf.foam;
        s.disp = wf.disp;
    }

    // Shared flow chop (rivers/rapids/estuaries) adds normal detail and
    // whitewater localized around rocks/shallows.
    vec2 flowGrad = waterFlowChopGradient(wp, evalPos, baseN, time, env);
    s.flowFoam = waterFlowSheetFoam(wp, evalPos, baseN, time, env);

    vec3 up = abs(baseN.y) < 0.999 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 T = normalize(cross(up, baseN));
    vec3 B = cross(baseN, T);
    vec3 gradWorld = vec3(wf.grad.x + flowGrad.x, 0.0,
                          wf.grad.z + flowGrad.y);
    vec3 n = normalize(baseN - dot(gradWorld, T) * T - dot(gradWorld, B) * B);
    if (!(dot(n, n) > 0.25)) n = baseN;
    if (dot(n, baseN) < 0.0) n = -n;

    // Rain ripple normal (profile-scaled, shared clock; works with or without
    // the surface-water tile simulation enabled).
    vec2 rainGrad = waterRainRippleGradient(wp, evalPos, time) * 0.65;
    vec3 rainVec = vec3(rainGrad.x, 0.0, rainGrad.y);
    n = normalize(n - dot(rainVec, T) * T - dot(rainVec, B) * B);

    // Per-pixel FBM + finest-band ripple detail.
    vec2 waveDir = normalize(env.waveDir + vec2(1.0e-5, 0.0));
    float rippleDetail = clamp(detailScale * mix(0.65, 1.0, wp.smallWaveDetail * 0.5), 0.0, 1.0);
    n = waterRippleNormal(n, baseN, evalPos, waveDir, time, wp, rippleDetail);
    if (!(dot(n, n) > 0.25)) n = baseN;
    if (dot(n, baseN) < 0.0) n = -n;
    s.normal = n;
    s.foam = clamp(max(s.foam, s.flowFoam), 0.0, 1.0);
    return s;
}

// Legacy 6-argument entry point: normal/height at the flat SDF hit point.
RmWaterSurface rmWaterSurface(WaterParamsNamed wp, vec3 p, vec3 N, float detail,
                               vec2 dPosdx, vec2 dPosdy) {
    vec3 ignoredPos;
    return rmWaterSurfaceInternal(wp, p, N, detail, dPosdx, dPosdy,
                                  vec3(0.0), 0.0, -1.0, false, ignoredPos);
}

// Displaced-surface entry point for the surface hook: re-intersects the
// analytic wave geometry along the camera ray and optionally consumes the
// measured water-column depth for shoaling/breaking/flow physics.
RmWaterSurface rmWaterSurfaceDisplaced(WaterParamsNamed wp, vec3 p, vec3 N,
                                       float detail, vec2 dPosdx, vec2 dPosdy,
                                       vec3 rd, float tHit, float depth,
                                       out vec3 displacedPos) {
    return rmWaterSurfaceInternal(wp, p, N, detail, dPosdx, dPosdy,
                                  rd, tHit, depth, true, displacedPos);
}

// Depth-only update hook: recompute the surface with the measured depth once
// the refracted bed lobe has resolved it (shoaling/breaking/flow foam).
RmWaterSurface rmWaterSurfaceWithDepth(WaterParamsNamed wp, vec3 p, vec3 N,
                                       float detail, vec2 dPosdx, vec2 dPosdy,
                                       vec3 rd, float tHit, float depth,
                                       out vec3 displacedPos) {
    return rmWaterSurfaceInternal(wp, p, N, detail, dPosdx, dPosdy,
                                  rd, tHit, depth, true, displacedPos);
}

#endif // RAYMARCHWATERSURFACE_GLSL
