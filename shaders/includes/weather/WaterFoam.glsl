#ifndef WATER_FOAM_GLSL
#define WATER_FOAM_GLSL

// ── Water foam, shoreline contact and in-scatter helpers ────────────────────
//
// The SDF water path (RaymarchShadeBody::shadeRaymarchWaterSDF) consumes the
// existing per-layer WaterSettings foam/volumetric block that was authored and
// uploaded by WaterRenderer but previously unused by the raymarch shaders.
// Everything here is a pure analytic function of world position, the live water
// parameters, the already-evaluated Gerstner wave sample and the measured water
// column depth. No descriptor, extra wave evaluation or extra secondary ray is
// needed.
//
// Inputs are already range-clamped by the CPU upload / WaterParamsNamed; the
// helpers additionally clamp intermediate values so malformed settings cannot
// produce NaN/Inf.

#include "../noise/Perlin2D.glsl"
#include "../../types/WaterParamsNamed.glsl"

// Advected 2D foam breakup noise in [0,1]. `foamNoisePeriodScale` is already
// 1/period (WaterRenderer::waterGpuPeriodsToScales), so both the spatial
// frequency and the two-octave detail stay coherent in world metres.
float waterFoamNoise(vec3 p, float time, WaterParamsNamed wp) {
    const float scale = max(wp.foamNoisePeriodScale, 1.0e-6);
    const float speed = wp.foamNoiseSpeed;
    const vec2 axisA = vec2(0.8660254, 0.5);
    const vec2 axisB = vec2(-0.5, 0.8660254);
    vec2 q = vec2(dot(p.xz, axisA), dot(p.xz, axisB)) * scale;
    float t = time * speed;
    float n = perlin2(q + vec2(t, -t * 0.37));
    n += 0.5 * perlin2(q * 2.17 - vec2(t * 0.7, t * 0.51) + vec2(13.7, 4.1));
    return clamp(0.5 + (n / 1.5), 0.0, 1.0);
}

// Shared near-shore depth mask. `depth` is the measured normal water-column
// depth from the refraction lobe; negative means unavailable, which must not
// be mistaken for a waterline depth. The band matches the calibrated shoreline
// contact falloff: squared falloff over the edge-derived foamContactWidth.
float waterShoreFoamMask(float depth, WaterParamsNamed wp) {
    if (depth < 0.0) return 0.0;
    const float width = max(wp.foamContactWidth, 1.0e-3);
    const float edge = mix(0.65, 0.05, clamp(wp.foamEdge, 0.0, 1.0));
    const float bandEdge = mix(width, width * 0.45, 1.0 - edge);
    float band = 1.0 - smoothstep(0.0, bandEdge, max(depth, 0.0));
    return band * band;
}

// Breaking-crest whitewater. `crest` is the normalised Gerstner profile
// (wf.swell, [-1,1]) and `slope` its normalised phase derivative, so no second
// wave field evaluation is required. The threshold/edge/coverage fields match
// WaterSettings: foamCrestThreshold, foamEdge, foamCoverage, foamColorAmount,
// foamNoiseAmount, foamMaskFloor. Crest foam is gated to the same near-shore
// depth band as contact foam so open water stays free of offshore whitecaps.
float waterCrestFoam(float crest, float slope, vec3 p, float time,
                     float depth, WaterParamsNamed wp) {
    if (!wp.enableFoam || !wp.enableWaves) return 0.0;
    const float shore = waterShoreFoamMask(depth, wp);
    if (shore <= 0.0) return 0.0;

    const float edge = mix(0.55, 0.06, clamp(wp.foamEdge, 0.0, 1.0));
    const float threshold = clamp(wp.foamCrestThreshold, -1.0, 1.0);
    float crestMask = smoothstep(threshold - edge * 0.5,
                                 threshold + edge * 0.5, crest);
    // A breaking crest also leaves a trailing foam band whose memory decays
    // with optical distance; foamDecay is extinction per metre below a break.
    // Gate the trail with the crest so calm troughs stay clean water.
    float decay = exp(-max(depth, 0.0) * max(wp.foamDecay, 0.0) * 4.0);
    float trailGate = smoothstep(threshold - 0.35, threshold + 0.25, crest);
    float trail = trailGate * clamp(slope * 0.25 + 0.5, 0.0, 1.0) *
                  mix(1.0, 0.35, clamp(wp.foamTrailPhase, 0.0, 1.0));
    float noise = waterFoamNoise(p, time, wp);
    // The authored noise amount controls how strongly the advected pattern
    // opens holes in the foam sheet (0 = solid, 1 = fully broken lace).
    float breakup = mix(1.0, smoothstep(0.18, 0.82, noise + 0.08),
                        clamp(wp.foamNoiseAmount * 2.8, 0.0, 1.0));
    float coverage = clamp(wp.foamCoverage, 0.0, 1.0);
    float floorFoam = clamp(wp.foamMaskFloor, 0.0, 1.0) * 0.12;
    float mask = max(crestMask + 0.18 * trail * decay, floorFoam) *
                 breakup * coverage;
    return clamp(mask * shore, 0.0, 1.0) * clamp(wp.foamColorAmount, 0.0, 1.0);
}

// Shoreline contact foam: peaks where the measured water column depth goes to
// zero and falls off over foamContactWidth. `depth < 0` means the refraction
// lobe did not provide a depth (gated off or no bed hit); returning 0 avoids
// launching an extra depth ray just to draw foam.
float waterContactFoam(float depth, float crest, vec3 p, float time,
                       WaterParamsNamed wp) {
    if (!wp.enableFoam || depth < 0.0) return 0.0;
    const float amount = clamp(wp.foamContactAmount, 0.0, 1.0);
    const float alpha = clamp(wp.foamContactAlpha, 0.0, 1.0);
    if (amount <= 0.0 || alpha <= 0.0) return 0.0;

    // Hard edges narrow the transition near the waterline; soft edges widen it.
    // Square the depth falloff so the foam concentrates near the waterline
    // instead of blanketing a gently sloping shallow shelf.
    const float band = waterShoreFoamMask(depth, wp);
    // The contact line advances and retreats with the passing swell.
    float pulse = mix(clamp(wp.foamContactFloor, 0.0, 1.0), 1.0,
                      smoothstep(-0.35, 0.65, crest));
    float noise = waterFoamNoise(p, time, wp);
    float breakup = mix(1.0, smoothstep(0.12, 0.86, noise + 0.12),
                        clamp(wp.foamNoiseAmount * 2.8, 0.0, 1.0));
    return clamp(band * pulse * breakup * amount * alpha, 0.0, 1.0) *
           clamp(wp.foamColorAmount, 0.0, 1.0);
}

// Foam radiance: white diffuse + a small view-independent ambient floor so
// shaded surf does not disappear. `sunVisibility` is 1 - surfaceShadow
// (1 = lit, 0 = blocked), matching the water lighting convention.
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

// Henyey-Greenstein phase normalised to 1/(4*pi) at g=0 (the same physical
// form used by Atmosphere.glsl; clamped for numerical safety).
float waterVolumetricPhase(float cosTheta, float g) {
    const float gg = clamp(g, -0.95, 0.95);
    const float g2 = gg * gg;
    const float denom = max(1.0 + g2 - 2.0 * gg * cosTheta, 1.0e-4);
    return (1.0 - g2) / pow(denom, 1.5) * 0.07957747154594767;
}

// Single-scattering in-scatter along the refracted water column. The bed
// colour already carries Beer-Lambert extinction and absorption; this adds the
// sun-lit volume between the interface and the bed without adding a new light
// ray. `depth` is the measured normal water depth in metres.
vec3 waterVolumetricInscatter(WaterParamsNamed wp, vec3 viewDir,
                              vec3 sunDir, float depth, vec3 sunColor) {
    if (!wp.enableVolumetric || wp.volumetricStrength <= 0.0 ||
        wp.volumetricDensity <= 0.0 || depth <= 0.0) {
        return vec3(0.0);
    }
    const float opticalDepth = wp.volumetricDensity * depth;
    const float scatterFraction = 1.0 - exp(-opticalDepth);
    const float mu = clamp(dot(normalize(viewDir), normalize(sunDir)),
                           -1.0, 1.0);
    const float phase = waterVolumetricPhase(mu, wp.volumetricPhaseG);
    // Scale the normalised phase into the same exposure range as the water
    // surface direct term; clamped so extreme g stays finite.
    const float phaseScale = clamp(4.0 * 3.14159265359 * phase, 0.0, 4.0);
    return max(wp.volumetricColor, vec3(0.0)) *
           max(wp.volumetricStrength, 0.0) * scatterFraction *
           (0.35 + 0.65 * phaseScale) * max(sunColor, vec3(0.0));
}

// Direction of the authored fallback wave train (used by the shore-direction
// debug view where the SDF raymarch path has no screen-space depth gradient).
vec2 waterFallbackWaveDir(WaterParamsNamed wp) {
    vec2 d = wp.waveDirection;
    float l2 = dot(d, d);
    return l2 > 1.0e-8 ? d * inversesqrt(l2) : vec2(0.0, 1.0);
}

#endif // WATER_FOAM_GLSL
