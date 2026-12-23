#ifndef WATER_FOAM_GLSL
#define WATER_FOAM_GLSL

// ── Water foam, whitewater, shoreline contact and in-scatter ───────────────
// Distinct foam sources share one advected noise field and the live wave /
// shoreline state:
//   * open-water whitecaps (wind/steepness driven, offshore),
//   * breaking/curling crest whitewater in the surf zone,
//   * shoreline run-up/backwash contact and trailing wet-sand foam,
//   * flow turbulence / obstacle-impact foam for rivers, rapids and falls,
//   * rain splash foam.
// Existing call signatures are preserved; legacy Custom defaults (all new
// strengths 0) reproduce the previous crest/contact foam.
//
// Requires WaterParamsNamed.glsl and sky (SceneBindings) for rain intensity.
#include "../noise/Perlin2D.glsl"
#include "../../types/WaterParamsNamed.glsl"
#include "WaterShoreline.glsl"

// Advected 2D foam breakup noise in [0,1]. Flow environments advect the
// domain along the current direction (no second clock; `time` is shared).
float waterFoamNoise(vec3 p, float time, WaterParamsNamed wp) {
    const float scale = max(wp.foamNoisePeriodScale, 1.0e-6);
    const float speed = wp.foamNoiseSpeed;
    vec2 flow = wp.flowDirection * (wp.flowSpeed * 0.05);
    vec2 stream = flow * time;
    const vec2 axisA = vec2(0.8660254, 0.5);
    const vec2 axisB = vec2(-0.5, 0.8660254);
    vec2 q = vec2(dot(p.xz, axisA), dot(p.xz, axisB)) * scale;
    q -= vec2(dot(stream, axisA), dot(stream, axisB)) * scale;
    float t = time * speed;
    float n = perlin2(q + vec2(t, -t * 0.37));
    n += 0.5 * perlin2(q * 2.17 - vec2(t * 0.7, t * 0.51) + vec2(13.7, 4.1));
    // Fine turbulence octave for rapids/falls and wind chop.
    float turb = clamp(wp.flowTurbulence * 0.5, 0.0, 1.5);
    if (turb > 0.01) {
        n += 0.35 * turb * perlin2(q * 4.3 + vec2(-t * 1.3, t * 0.9) +
                                   vec2(4.2, 9.1) + stream);
    }
    return clamp(0.5 + (n / 1.5), 0.0, 1.0);
}

// Shared near-shore depth mask (legacy quadratic falloff over contact width).
float waterShoreFoamMask(float depth, WaterParamsNamed wp) {
    if (depth < 0.0) return 0.0;
    const float width = max(wp.foamContactWidth, 1.0e-3);
    const float edge = mix(0.65, 0.05, clamp(wp.foamEdge, 0.0, 1.0));
    const float bandEdge = mix(width, width * 0.45, 1.0 - edge);
    float band = 1.0 - smoothstep(0.0, bandEdge, max(depth, 0.0));
    return band * band;
}

float waterFoamBreakup(float noise, WaterParamsNamed wp) {
    return mix(1.0, smoothstep(0.18, 0.82, noise + 0.08),
               clamp(wp.foamNoiseAmount * 2.8, 0.0, 1.0));
}

// Open-water wind whitecaps: driven by crest steepness + profile threshold,
// gated by wind whitecap response and foamWhitecapStrength. Independent of
// the shore mask so open ocean / rough sea / stormy sea show whitecaps.
float waterWhitecapFoam(float crest, float slope, float depth, vec3 p,
                        float time, WaterParamsNamed wp) {
    if (!wp.enableFoam || !wp.enableWaves) return 0.0;
    float strength = clamp(wp.foamWhitecapStrength * wp.windWhitecapResponse, 0.0, 1.0);
    if (strength <= 0.0) return 0.0;
    float steep = 0.55 * abs(crest) + 0.45 * clamp(0.5 + 0.5 * slope, 0.0, 1.0);
    float threshold = clamp(wp.foamWhitecapThreshold, 0.0, 1.0);
    float spread = max(wp.foamSpread, 0.1);
    float mask = smoothstep(threshold - 0.10 / spread,
                            threshold + 0.18 / spread, steep);
    float noise = waterFoamNoise(p, time, wp);
    float lace = smoothstep(0.42, 0.86, noise + 0.15 * steep);
    float coverage = clamp(wp.foamCoverage, 0.0, 1.0);
    float edge = mix(0.55, 0.06, clamp(wp.foamEdge, 0.0, 1.0));
    float hard = mix(mask, smoothstep(threshold - edge * 0.5,
                                      threshold + edge * 0.5, steep), 0.5);
    float depthFade = depth < 0.0 ? 1.0 : 1.0 - smoothstep(0.0, wp.shoreBreakingDepth * 1.5, depth);
    return clamp(hard * mix(0.55, 1.0, lace) * strength * coverage *
                 (0.35 + 0.65 * depthFade), 0.0, 1.0) *
           clamp(wp.foamColorAmount, 0.0, 1.0);
}

// Breaking-crest whitewater + trailing decay. Near the shore the breaking
// release follows depth and crest steepness; legacy Custom defaults reproduce
// the previous near-shore crest foam.
float waterCrestFoam(float crest, float slope, vec3 p, float time,
                     float depth, WaterParamsNamed wp) {
    if (!wp.enableFoam || !wp.enableWaves) return 0.0;

    float coverage = clamp(wp.foamCoverage, 1.0e-3, 1.0);
    float amount = clamp(wp.foamColorAmount, 0.0, 1.0);
    float edge = mix(0.55, 0.06, clamp(wp.foamEdge, 0.0, 1.0));
    float threshold = clamp(wp.foamCrestThreshold, -1.0, 1.0);
    float noise = waterFoamNoise(p, time, wp);
    float breakup = waterFoamBreakup(noise, wp);

    // Legacy near-shore crest foam (also contributes for Custom/old scenes).
    float legacy = 0.0;
    if (depth >= 0.0) {
        float shore = waterShoreFoamMask(depth, wp);
        if (shore > 0.0) {
            float crestMask = smoothstep(threshold - edge * 0.5,
                                         threshold + edge * 0.5, crest);
            float decay = exp(-max(depth, 0.0) * max(wp.foamDecay, 0.0) * 4.0);
            float trailGate = smoothstep(threshold - 0.35, threshold + 0.25, crest);
            float trail = trailGate * clamp(slope * 0.25 + 0.5, 0.0, 1.0) *
                          mix(1.0, 0.35, clamp(wp.foamTrailPhase, 0.0, 1.0));
            float floorFoam = clamp(wp.foamMaskFloor, 0.0, 1.0) * 0.12;
            legacy = clamp(max(crestMask + 0.18 * trail * decay, floorFoam) *
                           breakup * coverage * shore, 0.0, 1.0);
        }
    }

    // Profile whitecaps (offshore + near shore) and breaking whitewater.
    float whitecap = waterWhitecapFoam(crest, slope, depth, p, time, wp);
    float breaking = 0.0;
    if (wp.foamBreakingStrength > 0.0 || wp.shoreShoalingStrength > 0.0) {
        WaterShoreState shore = waterShoreState(wp, depth,
            waterAuthoredShoreDir(wp), crest, slope, time, p);
        float breakGate = shore.breaking * wp.foamBreakingStrength;
        float crestShape = smoothstep(threshold - 0.25, threshold + 0.3,
                                      crest + 0.35 * clamp(0.5 + 0.5 * slope, 0.0, 1.0));
        float decay = exp(-max(depth, 0.0) * max(wp.foamDecay, 0.0) *
                          mix(4.0, 1.2, clamp(wp.foamTrailPhase, 0.0, 1.0)));
        float trail = crestShape * mix(0.35, 1.0, decay) *
                      (0.45 + 0.55 * clamp(shore.surfZone + shore.breaking, 0.0, 1.0));
        breaking = clamp(max(breakGate, trail * 0.55 * wp.foamBreakingStrength) *
                         breakup * coverage, 0.0, 1.0);
    }

    // Flow turbulence / rapids / waterfall / obstacle-impact foam.
    float flowFoam = 0.0;
    int flowModeInt = wp.flowMode;
    float turbStrength = clamp(wp.foamTurbulenceStrength, 0.0, 1.0);
    if (flowModeInt != 0 && (turbStrength > 0.0 || wp.flowTurbulence > 0.0)) {
        float flowN = waterFoamNoise(p * 1.5 + vec3(0.0, time * wp.flowSpeed * 0.2, 0.0),
                                     time, wp);
        float streak = smoothstep(0.38, 0.82, flowN);
        float rapids = flowModeInt == 2 ? 1.0 : (flowModeInt == 3 ? 0.85 : 0.55);
        float shallowBoost = 1.0;
        if (depth >= 0.0) {
            shallowBoost = 1.0 - smoothstep(0.0, max(wp.shoreBreakingDepth * 1.8, 1.0), depth);
            shallowBoost = mix(0.35, 1.0, shallowBoost);
        }
        float obstacle = clamp(wp.flowObstacleInteraction, 0.0, 2.0) *
                         smoothstep(0.5, 0.85, waterFoamNoise(p * 2.3, time, wp)) *
                         (depth >= 0.0 ? shallowBoost : 0.35);
        float base = clamp(turbStrength * 0.75 + wp.flowTurbulence * 0.18 *
                           (flowModeInt == 3 ? 1.2 : 0.75), 0.0, 1.0);
        flowFoam = clamp((streak * base * rapids + obstacle * 0.65) *
                         shallowBoost * breakup * coverage, 0.0, 1.0);
    }

    // Rain splash foam (shared precipitation intensity).
    float rainSplash = 0.0;
    if (wp.rainSplashStrength > 0.0 && wp.rainResponse > 0.0) {
        float rain = clamp(sky.precipitationFx.x, 0.0, 4.0);
        if (rain > 0.01) {
            float splashN = smoothstep(0.55, 0.9,
                waterFoamNoise(p * 2.7 + vec3(0.0, time * 0.6, 0.0), time, wp));
            rainSplash = splashN * clamp(rain * 0.35, 0.0, 1.0) *
                         wp.rainSplashStrength * wp.rainResponse * coverage;
        }
    }

    float mask = max(max(legacy, breaking), max(whitecap, flowFoam));
    mask = max(mask, rainSplash * 0.6);
    return clamp(mask * amount, 0.0, 1.0);
}

// Shoreline contact foam: roams with run-up/backwash when the profile enables
// swash; legacy Custom defaults keep the previous crest-pulsed contact line.
float waterContactFoam(float depth, float crest, vec3 p, float time,
                       WaterParamsNamed wp) {
    if (!wp.enableFoam || depth < 0.0) return 0.0;
    const float amount = clamp(wp.foamContactAmount, 0.0, 1.0);
    const float alpha = clamp(wp.foamContactAlpha, 0.0, 1.0);
    if (amount <= 0.0 || alpha <= 0.0) return 0.0;

    bool swashActive = wp.shoreRunupHeight > 0.001 ||
                       wp.shoreBackwashStrength > 0.001 ||
                       wp.shoreWetSandFoam > 0.001 ||
                       wp.shoreFoamStrength > 1.001;
    float baseBand = waterShoreFoamMask(depth, wp);
    float pulse = mix(clamp(wp.foamContactFloor, 0.0, 1.0), 1.0,
                      smoothstep(-0.35, 0.65, crest));
    float wetTrail = 0.0;
    if (swashActive) {
        WaterShoreState shore = waterShoreState(wp, depth,
            waterAuthoredShoreDir(wp), crest, 0.0, time, p);
        // Run-up pushes the foam line up the beach (smaller effective depth),
        // backwash leaves a trailing sheet.
        float runupShift = waterShoreRunupOffset(shore, wp);
        float effDepth = max(depth - runupShift, 0.0);
        float width = max(wp.foamContactWidth, 1.0e-3) * wp.foamSpread;
        float band = 1.0 - smoothstep(0.0, width, effDepth);
        band = mix(band, band * band, clamp(wp.foamEdge, 0.0, 1.0));
        float surfline = mix(clamp(wp.foamContactFloor, 0.0, 1.0), 1.0,
                             clamp(0.35 + 0.45 * shore.runup +
                                   0.35 * shore.breaking, 0.0, 1.0));
        float pulseSwash = surfline * (0.65 + 0.35 * shore.swash);
        baseBand = max(band * pulseSwash, baseBand * 0.35);
        // Wet-sand trailing band behind the run-up/backwash limit.
        float trailWidth = width * (1.0 + 1.3 * wp.shoreWetSandFoam);
        float trailBand = (1.0 - smoothstep(0.0, max(trailWidth, 1.0e-3),
                                            effDepth)) *
                          clamp(wp.shoreWetSandFoam * (0.35 + 0.4 * shore.backwash), 0.0, 1.0);
        wetTrail = trailBand;
        pulse = pulseSwash;
    }
    float noise = waterFoamNoise(p, time, wp);
    float breakup = mix(1.0, smoothstep(0.12, 0.86, noise + 0.12),
                        clamp(wp.foamNoiseAmount * 2.8, 0.0, 1.0));
    float shoreStrength = clamp(wp.shoreFoamStrength > 0.0 ? wp.shoreFoamStrength : 1.0,
                                0.0, 2.0);
    float foam = max(baseBand * pulse, wetTrail * 0.65) * breakup *
                 amount * alpha * shoreStrength;
    return clamp(foam, 0.0, 1.0) * clamp(wp.foamColorAmount, 0.0, 1.0);
}

// Foam radiance: white diffuse + view-independent ambient floor.
vec3 waterFoamRadiance(WaterParamsNamed wp, vec3 sunColor,
                       float sunVisibility) {
    const vec3 base = max(wp.foamColor, vec3(0.0));
    const float sun = clamp(sunVisibility, 0.0, 1.0);
    const float diffuse = mix(clamp(wp.foamDiffuseFloor, 0.0, 1.0), 1.0,
                              sun * 0.85);
    const float ambient = clamp(wp.foamAmbient, 0.0, 2.0);
    return base * (max(sunColor, vec3(0.0)) * diffuse +
                   vec3(0.42, 0.48, 0.58) * ambient);
}

// Henyey-Greenstein phase normalised to 1/(4*pi) at g=0.
float waterVolumetricPhase(float cosTheta, float g) {
    const float gg = clamp(g, -0.95, 0.95);
    const float g2 = gg * gg;
    const float denom = max(1.0 + g2 - 2.0 * gg * cosTheta, 1.0e-4);
    return (1.0 - g2) / pow(denom, 1.5) * 0.07957747154594767;
}

// Single-scattering in-scatter along the refracted water column. The
// scattering colour/scale fields drive the body tint; turbidity adds a
// sediment-scattered component.
vec3 waterVolumetricInscatter(WaterParamsNamed wp, vec3 viewDir,
                              vec3 sunDir, float depth, vec3 sunColor) {
    if (!wp.enableVolumetric || wp.volumetricStrength <= 0.0 ||
        wp.volumetricDensity <= 0.0 || depth <= 0.0) {
        return vec3(0.0);
    }
    float density = wp.volumetricDensity + wp.turbidity * 0.05 +
                    wp.suspendedParticleDensity * 0.03;
    const float opticalDepth = density * depth;
    const float scatterFraction = 1.0 - exp(-opticalDepth);
    const float mu = clamp(dot(normalize(viewDir), normalize(sunDir)),
                           -1.0, 1.0);
    const float phase = waterVolumetricPhase(mu, wp.volumetricPhaseG);
    const float phaseScale = clamp(4.0 * 3.14159265359 * phase, 0.0, 4.0);
    vec3 scatter = mix(max(wp.volumetricColor, vec3(0.0)),
                       max(wp.scatteringColor, vec3(0.0)),
                       0.5) * max(wp.scatteringScale, 0.0);
    scatter = mix(scatter, max(wp.turbidityColor, vec3(0.0)),
                  clamp(wp.flowSediment * 0.5 + wp.turbidity * 0.35, 0.0, 0.7));
    return scatter * max(wp.volumetricStrength, 0.0) * scatterFraction *
           (0.35 + 0.65 * phaseScale) * max(sunColor, vec3(0.0));
}

// Direction of the authored fallback wave train.
vec2 waterFallbackWaveDir(WaterParamsNamed wp) {
    vec2 d = wp.waveDirection;
    float l2 = dot(d, d);
    return l2 > 1.0e-8 ? d * inversesqrt(l2) : vec2(0.0, 1.0);
}

#endif // WATER_FOAM_GLSL
