#ifndef WATER_SHORELINE_GLSL
#define WATER_SHORELINE_GLSL

// ── Water shoreline physics ────────────────────────────────────────────────
// Depth-driven deep-water -> intermediate refraction -> shoaling ->
// steepening/breaking -> swash/run-up/backwash transitions. The measured
// water-column depth (or -1 when unavailable) is the primary input; no extra
// depth ray march is issued here. All transitions are continuous.
//
// Requires WaterParamsNamed.glsl (decoded WaterParams) to be included first.
#include "../../types/WaterParamsNamed.glsl"

struct WaterShoreState {
    float depth;         // non-negative effective depth (m)
    float depthKnown;    // 1 when measured depth was supplied, 0 for deep sentinel
    float shoaling;      // 0..1 shoaling influence
    float shoalGain;     // height amplification factor (Green's-law-like)
    float breaking;      // 0..1 breaking/whitewater release
    float surfZone;      // 0..1 inside the breaker/foam zone
    float swash;         // -1..1 run-up (+)/backwash (-) phase
    float runup;         // 0..1 uprush weight
    float backwash;      // 0..1 backwash weight
    float shoreBlend;    // 0..1 blend toward authored shore direction
    vec2 shoreDirection; // unit direction toward shore (world XZ)
};

float waterShoreHash(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453123);
}

vec2 waterAuthoredShoreDir(WaterParamsNamed wp) {
    vec2 d = wp.waveDirection;
    float l2 = dot(d, d);
    return l2 > 1.0e-8 ? d * inversesqrt(l2) : vec2(0.0, 1.0);
}

// Bend the wave propagation direction toward the shore normal in shallow
// water (Snell-like refraction approximation; optional caller depth gradient
// points toward decreasing depth). Continuous and unit-length.
vec2 waterShoreRefractDir(WaterParamsNamed wp, vec2 waveDirIn,
                          float shoaling01, vec2 depthGrad) {
    vec2 dir = (dot(waveDirIn, waveDirIn) > 1.0e-6)
        ? normalize(waveDirIn) : waterAuthoredShoreDir(wp);
    vec2 shore = waterAuthoredShoreDir(wp);
    if (dot(depthGrad, depthGrad) > 1.0e-8)
        shore = normalize(depthGrad);
    float blend = clamp(wp.shoreRefractionStrength * clamp(shoaling01, 0.0, 1.0),
                        0.0, 0.95);
    vec2 mixed = normalize(mix(dir, shore, blend) + vec2(1.0e-5, 0.0));
    return mixed;
}

vec2 waterShoreRefractDir(WaterParamsNamed wp, vec2 waveDirIn,
                          float shoaling01) {
    return waterShoreRefractDir(wp, waveDirIn, shoaling01, vec2(0.0));
}

// Depth/swash state shared by surface, foam, optics and caustics.
WaterShoreState waterShoreState(WaterParamsNamed wp, float depth,
                                vec2 waveDir, float crest, float slope,
                                float time, vec3 p) {
    WaterShoreState s;
    float breakD = max(wp.shoreBreakingDepth, 0.05f);
    float sentinel = max(breakD * 4.0, max(wp.shoreWaveFade, 1.0));
    s.depthKnown = depth >= 0.0 ? 1.0 : 0.0;
    s.depth = s.depthKnown > 0.5 ? max(depth, 0.0) : sentinel;
    float d = s.depth;

    float strength = clamp(wp.shoreShoalingStrength, 0.0, 1.0);
    // Shoaling influence: 0 in deep water, 1 inside the breaking zone.
    s.shoaling = strength * (1.0 - smoothstep(breakD * 2.5, max(wp.shoreWaveFade, breakD * 4.0), d));
    // Green's-law-like growth (h_deep/h)^(1/4), bounded; deep water stays
    // ~1 (no artificial attenuation), shoaling rises monotonically toward
    // the break depth. Legacy strength 0 => 1.
    float deepRef = max(wp.shoreWaveFade, breakD * 4.0);
    float rawGain = clamp(pow(deepRef / max(d, breakD * 0.18), 0.25), 0.85, 3.0);
    s.shoalGain = mix(1.0, rawGain, s.shoaling);

    // Breaking steepness combines the Jacobian/crest-facing slope with depth.
    float steep = clamp(0.5 + 0.5 * slope, 0.0, 1.0);
    float depthBreak = 1.0 - smoothstep(breakD * 0.65, breakD * 1.35, d);
    float breaker = clamp(wp.shoreBreakingSteepness, 0.05, 1.0);
    float crestBreak = smoothstep(breaker * 0.65, breaker * 1.10,
                                  0.55 * abs(crest) + 0.45 * steep);
    // Breaking strength scales the release; keep legacy profiles (0) calm.
    s.breaking = clamp(depthBreak * crestBreak *
                         max(wp.foamBreakingStrength, strength * 0.55) *
                         clamp(strength + wp.foamBreakingStrength, 0.0, 1.5),
                       0.0, 1.0);
    s.surfZone = depthBreak * (0.35 + 0.65 * clamp(strength, 0.0, 1.0));

    // Swash: periodic run-up/backwash with deterministic along-shore timing
    // variation (secondary waves, no independent clock: caller passes the
    // shared sky.windTime). Irregular spacing comes from spatial hash phase.
    float period = max(wp.shoreSwashPeriod, 0.5);
    float jitter = waterShoreHash(floor(p.xz * 0.02) + vec2(7.1, 3.7));
    float phase = (time / period) * 6.28318530718 + jitter * 2.4
                + p.x * 0.013 + p.z * 0.011;
    float secondary = clamp(wp.shoreSecondaryWave, 0.0, 1.0);
    float wave = sin(phase) + secondary * 0.45 * sin(phase * 2.13 + 1.7);
    s.swash = clamp(wave, -1.0, 1.0);
    float swashZone = 1.0 - smoothstep(breakD * 0.6, max(wp.shoreRunupHeight * 4.0 + breakD, breakD * 2.0), d);
    s.runup = clamp(smoothstep(0.0, 0.85, s.swash) * swashZone, 0.0, 1.0);
    s.backwash = clamp(smoothstep(0.0, 0.85, -s.swash) * swashZone *
                         wp.shoreBackwashStrength, 0.0, 1.0);

    vec2 dir = (dot(waveDir, waveDir) > 1.0e-6) ? normalize(waveDir)
                                                : waterAuthoredShoreDir(wp);
    s.shoreDirection = waterShoreRefractDir(wp, dir, s.shoaling);
    s.shoreBlend = clamp(wp.shoreRefractionStrength * s.shoaling, 0.0, 0.95);
    return s;
}

// Height amplification/shore profile for one component; used by the wave
// field and foam so both stay coherent.
float waterShoreHeightScale(WaterShoreState s, WaterParamsNamed wp) {
    float gain = mix(1.0, s.shoalGain, clamp(wp.shoreShoalingStrength, 0.0, 1.0));
    float breakClip = mix(1.0, 0.55, s.breaking);
    return gain * breakClip;
}

// Crest curling/steepening profile near the break point: narrows and leans
// the crest forward without rotating the whole wave field.
float waterBreakingCurl(float crest, float slope, float breaking) {
    float lean = clamp(slope * 0.5 + 0.5, 0.0, 1.0);
    float curl = mix(crest, crest + 0.35 * lean * (0.5 + 0.5 * crest), breaking);
    return clamp(curl, -1.2, 1.2);
}

// Run-up/backwash waterline modulation (metres along the top face).
float waterShoreRunupOffset(WaterShoreState s, WaterParamsNamed wp) {
    float runup = max(wp.shoreRunupHeight, 0.0) * s.runup;
    float backwash = max(wp.shoreRunupHeight, 0.0) * 0.55 * s.backwash;
    return runup - backwash;
}

#endif // WATER_SHORELINE_GLSL
