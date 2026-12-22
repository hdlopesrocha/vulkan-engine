#ifndef SURFACE_WATER_GLSL
#define SURFACE_WATER_GLSL

// Fragment-side sampling + shading contract for the sparse world-space
// surface-water pool (octree set 2 binding 6). Requires SceneBindings.glsl
// (sky UBO), DebugModes hashes (sdfHash from SdfNoise.glsl if available; a
// local hash is used otherwise) and SurfaceWaterCommon.glsl.

#include "SurfaceWaterCommon.glsl"

struct SurfaceWaterSample {
    float depth;
    float wetness;
    float rippleEnergy;
    float ripplePhase;
    vec2 rippleXZ;
};

struct SurfaceWaterShading {
    float depth;
    float wetness;
    float puddle;
    float ripple;
    float depthScale;
    vec2 rippleXZ;
};

float swShaderHash(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

// Bilinear world-space lookup around cell centres; out-of-window or inactive
// cells return dry zero values so tile seams stay continuous.
SurfaceWaterSample surfaceWaterSample(vec3 worldPos) {
    SurfaceWaterSample result;
    result.depth = 0.0;
    result.wetness = 0.0;
    result.rippleEnergy = 0.0;
    result.ripplePhase = 0.0;
    result.rippleXZ = vec2(0.0);
    if (sky.surfaceWaterLayout.w < 0.5) return result;
    vec4 grid = swParamGrid();
    float cellSize = max(grid.z, 0.01);
    vec2 g = worldPos.xz / cellSize - vec2(0.5);
    vec2 f = fract(g);
    ivec2 c0 = ivec2(floor(g));
    vec4 acc = vec4(0.0);
    float wsum = 0.0;
    for (int j = 0; j < 2; ++j) {
        for (int i = 0; i < 2; ++i) {
            vec2 bw = vec2(i == 0 ? 1.0 - f.x : f.x,
                           j == 0 ? 1.0 - f.y : f.y);
            float wgt = bw.x * bw.y;
            ivec2 wc = c0 + ivec2(i, j);
            vec4 gr, dy, ex;
            if (swReadCellFrom(false, wc, gr, dy, ex)) {
                acc += dy * wgt;
                wsum += wgt;
            }
        }
    }
    if (wsum > 1e-5) acc /= wsum;
    result.depth = max(acc.x, 0.0);
    result.wetness = clamp(acc.y, 0.0, 1.0);
    result.rippleEnergy = max(acc.z, 0.0);
    result.ripplePhase = acc.w;
    return result;
}

// Procedural ripple normal perturbation from the stored ripple energy/phase
// and local precipitation intensity (no per-ripple geometry).
vec2 surfaceWaterRippleNormal(vec2 xz, float energy, float phase, float rainAmount) {
    float rippleIntensity = clamp(sky.surfaceWaterVisual.z, 0.0, 3.0);
    float amp = clamp(energy * 0.45 + rainAmount * 0.12, 0.0, 1.5) * rippleIntensity;
    if (amp <= 0.001) return vec2(0.0);
    float t = sky.windTime;
    vec2 cell = floor(xz * 1.35);
    vec2 local = fract(xz * 1.35) - 0.5;
    float h = swShaderHash(cell);
    vec2 centre = vec2(sin(h * 6.28 + t * 1.3), cos(h * 5.17 + t * 1.1)) * 0.28;
    vec2 d = local - centre;
    float r = length(d) + 1e-4;
    float ring = sin(r * 34.0 - phase * 2.2 - h * 6.28) * exp(-r * 4.5);
    vec2 grad = (d / r) * ring * amp * 0.6;
    // Fine rain-chop micro ripples.
    vec2 chop = vec2(sin(xz.y * 13.0 + t * 9.0 + h * 4.0),
                     cos(xz.x * 11.0 - t * 11.0 + h * 3.0));
    grad += chop * (rainAmount * 0.035 * rippleIntensity) * clamp(amp + 0.2, 0.0, 1.0);
    return grad;
}

SurfaceWaterShading sampleSurfaceWaterShading(vec3 worldPos) {
    SurfaceWaterShading result;
    SurfaceWaterSample s = surfaceWaterSample(worldPos);
    vec4 visual = sky.surfaceWaterVisual; // x threshold, y sensitivity, z ripple, w wetness response
    vec4 fx = sky.precipitationFx;
    float rainAmount = clamp(fx.x, 0.0, 4.0);
    float depthScale = max(visual.x / max(visual.y, 0.1), 1.0e-4);
    float wetness = clamp(s.wetness * max(visual.w, 0.0), 0.0, 1.0);
    // Continuous standing-water coverage: shallow film fades smoothly into
    // wet material, deeper water becomes a reflective puddle surface.
    float puddle = smoothstep(0.0, depthScale * 2.5, s.depth);
    wetness = max(wetness, clamp(puddle * 0.9, 0.0, 1.0));
    result.depth = s.depth;
    result.wetness = wetness;
    result.puddle = puddle;
    result.ripple = s.rippleEnergy;
    result.depthScale = depthScale;
    result.rippleXZ = surfaceWaterRippleNormal(worldPos.xz, s.rippleEnergy,
                                           s.ripplePhase, rainAmount);
    return result;
}

// Rain ripple perturbation for existing SDF/raster water layers (driven by the
// shared precipitation intensity and wind/time, no per-ripple geometry).
vec2 waterLayerRainRipple(vec2 xz, float detail) {
    float rain = clamp(sky.precipitationFx.x, 0.0, 4.0);
    if (sky.surfaceWaterLayout.w < 0.5 || rain <= 0.001) return vec2(0.0);
    float rippleIntensity = clamp(sky.surfaceWaterVisual.z, 0.0, 3.0);
    float t = sky.windTime;
    vec2 p = xz * (1.15 * max(detail, 0.25));
    vec2 cell = floor(p);
    vec2 local = fract(p) - 0.5;
    float h = swShaderHash(cell);
    float r = length(local) + 1e-4;
    float ring = sin(r * 30.0 - t * 10.0 - h * 6.28) * exp(-r * 4.0);
    vec2 grad = (local / r) * ring * clamp(rain * 0.16, 0.0, 0.55) * rippleIntensity;
    vec2 chop = vec2(sin(xz.y * 15.0 + t * 8.0), cos(xz.x * 13.0 - t * 9.0));
    grad += chop * clamp(rain * 0.05, 0.0, 0.18) * rippleIntensity;
    return grad;
}

#endif // SURFACE_WATER_GLSL
