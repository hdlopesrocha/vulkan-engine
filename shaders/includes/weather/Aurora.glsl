#ifndef AURORA_GLSL
#define AURORA_GLSL

// Aurora curtains after Inigo Quilez's "IFS fractals" article
// (https://iquilezles.org/articles/ifsfractals/), evaluated as a real GPU
// fractal: shaders/computation/weather/AuroraAccumulate.comp plays a chaos
// game over four affine contractions per thread, selecting each transform in
// proportion to |det A|, applying the animated twist, carrying a base-4 address
// for colour and binning every orbit point into a density/address grid.
// AuroraResolve.comp turns the bins into a 256x256 RGBA32F texture array with a
// 3x3 density smoothing and a 5x5 separable Gaussian glow (r = density,
// g = mean address). The sky shaders sample that texture here instead of
// splatting a short orbit per pixel.
//
// Switchable aurora types selected by numeric `int(sky.auroraType + 0.5)`:
//   0 = Ifs                existing IFS texture-array sampler path below
//   1 = RidgedNoise        procedural ridged-fBm vertical curtains/rays
//   2 = Plasma             procedural layered sine plasma curtain
//   3 = PlasmaVortex       procedural swirling plasma vortex/ring/spiral
//   4 = VerticalVolumetric procedural 12-step ray-marched volumetric curtains
// Any invalid/out-of-range type falls back to 0. Types 1..4 live in
// AuroraVariants.glsl and are pure direction/time functions with no bindings;
// type 0 stays the IFS texture-array path.
//
// Requires the canonical `SkyUniform sky` block to be declared first
// (includes/weather/SkyView.glsl after SceneBindings.glsl), and for type 0 the
// scene descriptor set to expose the aurora texture array at binding 33. Fields
// read: auroraEnabled, auroraType, auroraIntensity, auroraColorLow/High,
// auroraHeight, auroraCoverage, auroraSpeed, auroraTwist, auroraGlow,
// auroraTime and (type 0 only) auroraFrame; type 0 also uses
// auroraIterations through the compute passes.
#include "AuroraIfs.glsl"
#include "AuroraVariants.glsl"

// Set 0 binding 33: 3-layer RGBA32F aurora texture written by the compute
// passes; layer selected per frame by sky.auroraFrame.
layout(set = 0, binding = 33) uniform sampler2DArray skyAuroraTex;

// Radiance of the aurora along a view direction.
//   dir      : normalized world-space view direction (Y up)
//   nightMask: 0..1 night weight (1 - dayFactor). Aurora is invisible by day.
// Returns vec3(0) when disabled, by day, below the horizon or (type 0)
// outside the aurora texture domain, so an aurora-free sky stays bit-identical.
vec3 auroraRadiance(vec3 dir, float nightMask) {
    if (sky.auroraEnabled == 0u || sky.auroraIntensity <= 0.0 ||
        nightMask <= 0.001 || dir.y <= 0.0) {
        return vec3(0.0);
    }

    // Global sky clock (SkySphere::setCloudTime) scaled by the authored speed;
    // the curtains freeze when auroraSpeed is 0 instead of popping.
    const float time = sky.auroraTime * max(sky.auroraSpeed, 0.0);

    // Numeric type selector, clamped/fallback to IFS (0) for invalid values.
    // The range test before int() avoids int(NaN/Inf) while matching
    // int(sky.auroraType + 0.5) over the valid domain [-0.5, 4.5).
    const float auroraTypeValue = sky.auroraType;
    int auroraType = 0;
    if (auroraTypeValue >= -0.5 && auroraTypeValue < 4.5) {
        auroraType = int(auroraTypeValue + 0.5);
    }
    if (auroraType == 1) {
        return auroraRidgedNoise(dir, time, nightMask);
    }
    if (auroraType == 2) {
        return auroraPlasmaCurtain(dir, time, nightMask);
    }
    if (auroraType == 3) {
        return auroraPlasmaVortex(dir, time, nightMask);
    }
    if (auroraType == 4) {
        return auroraVerticalVolumetric(dir, time, nightMask);
    }

    // Azimuth/elevation with the same gentle drift as the sky (azimuth slides
    // with time and takes an elevation-linked wave warp so the band sways).
    const float el = asin(clamp(dir.y, -1.0, 1.0));
    const float az = atan(dir.z, dir.x) - time * 0.06
                   + 0.03 * sin(el * 5.0 + time * 0.4);

    // Sky patch -> IFS p-space -> texture uv, inverse of the mapping in
    // AuroraAccumulate.comp.
    const vec2 p = vec2(az / AURORA_AZ_SPAN,
                        (el - AURORA_EL_CENTER) / AURORA_EL_SPAN);
    const vec2 uv = p / (2.0 * AURORA_EXTENT) + 0.5;
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) {
        return vec3(0.0);
    }

    const float layer = float(clamp(int(sky.auroraFrame + 0.5),
                                    0, AURORA_LAYERS - 1));
    const vec4 texel = texture(skyAuroraTex, vec3(uv, layer));
    const float density = max(texel.r, 0.0);
    if (density <= 0.0) {
        return vec3(0.0);
    }
    const float address = clamp(texel.g, 0.0, 1.0);

    // Address colouring: the mean base-4 address of the bin picks a band along
    // the low/high gradient, biased by elevation like the original sky.
    const vec3 colour = mix(sky.auroraColorLow, sky.auroraColorHigh,
                            clamp(0.15 + 0.55 * address + 0.35 * el,
                                  0.0, 1.0));
    vec3 radiance = colour * (density * sky.auroraIntensity);

    // Horizon fade hides the base of the curtain; the top fade ends it at the
    // authored auroraHeight (dir.y) so it sits in the sky, not at the zenith.
    const float top = max(sky.auroraHeight, 0.05);
    radiance *= smoothstep(0.0, 0.08, dir.y);
    radiance *= 1.0 - smoothstep(top * 0.72, top, dir.y);
    return radiance * nightMask;
}

#endif // AURORA_GLSL
