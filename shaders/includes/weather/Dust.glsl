// Procedural ground flying-dust volumetric raymarch.
//
// No particles are simulated: the dust is a thin horizontal slab of animation-
// warped 3D value noise marched front-to-back along the view ray. The density
// combines
//   * signed FBM (smooth wisps) and turbulence (abs(noise), ragged puffs) in
//     one octave loop over sdfNoise(), mixed by sky.dustWarp.y;
//   * an animated domain warp (dustDomainWarp(), three time-scrolled
//     sdfNoise samples) for curling, wind-driven filaments;
//   * the shared wind field sampled once per ray at a probe inside the slab:
//     speed/gusts and tornadoes modulate lift and density, the local direction
//     stretches the noise into streaks and the host-integrated drift
//     sky.dustWind.xy advects the bulk pattern.
// All sampling is a pure function of world position and the shared clocks, so
// the dust is deterministic and needs no CPU state beyond the SkyUniform fields.
//
// Requires:
//   * the canonical `sky` SkyUniform block declared by the consumer (set 0
//     binding 6 in the scene set, binding 21 in the post-process set);
//   * WindField.glsl, included here, which declares `windField` at set 0
//     binding 27; Perlin.glsl must precede it and is included first;
//   * the fragment stage only: the march dithers its start with gl_FragCoord.
//
// raymarchGroundDust() returns premultiplied scattered radiance (rgb) and
// opacity (a):
//   finalColor = finalColor * (1.0 - dust.a) + dust.rgb;
#ifndef DUST_GLSL
#define DUST_GLSL

#include "../noise/Perlin.glsl"
#include "../sdf/SdfNoise.glsl"
#include "WindField.glsl"

bool dustFiniteScalar(float v) {
    return !(isnan(v) || isinf(v));
}

bool dustFinite3(vec3 v) {
    return !(any(isnan(v)) || any(isinf(v)));
}

bool dustFinite4(vec4 v) {
    return !(any(isnan(v)) || any(isinf(v)));
}

bool dustFiniteSettings() {
    return dustFinite4(sky.dustMode) &&
           dustFinite4(sky.dustShape) &&
           dustFinite4(sky.dustWarp) &&
           dustFinite4(sky.dustMaterial) &&
           dustFinite4(sky.dustColor) &&
           dustFinite4(sky.dustWind);
}

// Animated domain warp: three decorrelated, time-scrolled sdfNoise samples
// form a warp vector in [-1, 1]^3 and displace q by warpVec * amount.
// `amount` is in noise-cell units (0 disables the warp and skips the samples).
vec3 dustDomainWarp(vec3 q, float time, float amount) {
    if (!(amount > 0.0)) return q;
    vec3 warp = vec3(
        sdfNoise(q + vec3(0.0, 0.0, time * 0.11)),
        sdfNoise(q + vec3(17.3, 5.7, 41.1 + time * 0.09)),
        sdfNoise(q + vec3(-29.5, 43.2, 11.7 - time * 0.07))) * 2.0 - 1.0;
    return q + warp * amount;
}

// Raymarch the ground dust slab [baseHeight, baseHeight + height].
//   origin/dir  world-space ray (dir normalized internally)
//   maxT        farthest ray distance in metres
//   skyRadiance sampled sky colour for the ambient term
//   sunDir      direction toward the sun (normalized internally)
//   dayFactor   0 at night, 1 in full day
//   windTime    shared wind clock (seconds)
// Returns premultiplied scattered radiance (rgb) and opacity (a):
//   finalColor = finalColor * (1.0 - dust.a) + dust.rgb
// Early-outs with vec4(0.0) when disabled, density <= 0, maxT <= 0, an input
// or dust setting is non-finite, or the ray misses the slab.
vec4 raymarchGroundDust(vec3 origin, vec3 dir, float maxT,
                        vec3 skyRadiance, vec3 sunDir,
                        float dayFactor, float windTime) {
    if (sky.dustMode.x < 0.5) return vec4(0.0);
    float density = max(sky.dustMaterial.x, 0.0);
    if (!(density > 0.0)) return vec4(0.0);
    if (!(maxT > 0.0) || isinf(maxT)) return vec4(0.0);
    if (!dustFiniteSettings()) return vec4(0.0);
    if (!dustFinite3(origin) || !dustFinite3(dir) ||
        !dustFinite3(skyRadiance) || !dustFinite3(sunDir) ||
        !dustFiniteScalar(dayFactor) || !dustFiniteScalar(windTime)) {
        return vec4(0.0);
    }

    float dirLen = length(dir);
    if (!(dirLen > 1.0e-8) || isinf(dirLen)) return vec4(0.0);
    vec3 rd = dir / dirLen;

    // Slab bounds (metres). Height is floored so a degenerate layer stays a
    // thin volume instead of collapsing.
    float base = sky.dustMode.w;
    float height = max(sky.dustShape.x, 0.1);
    float top = base + height;
    if (!dustFiniteScalar(top)) return vec4(0.0);

    float limit = min(maxT, max(sky.dustMode.z, 0.0));
    if (!(limit > 0.0)) return vec4(0.0);

    float t0;
    float t1;
    if (abs(rd.y) < 1.0e-6) {
        // Horizontal ray: only inside the slab counts, and it starts at the
        // camera (t0 = 0).
        if (origin.y < base || origin.y > top) return vec4(0.0);
        t0 = 0.0;
        t1 = limit;
    } else {
        float invDy = 1.0 / rd.y;
        float ta = (base - origin.y) * invDy;
        float tb = (top - origin.y) * invDy;
        t0 = max(min(ta, tb), 0.0);
        t1 = min(max(ta, tb), limit);
    }
    if (!(t1 > t0)) return vec4(0.0);

    // Shared wind: one sample per ray at a probe inside the slab. The local
    // velocity (ambient fBm + tornadoes, m/s) drives lift/density and the
    // streak direction.
    float probeT = t0 + min(t1 - t0, height) * 0.25;
    vec3 probe = origin + rd * probeT;
    probe.y = clamp(probe.y, base, top);
    vec3 localWind = windSVF(probe, windTime);
    if (!dustFinite3(localWind)) localWind = vec3(0.0);
    float windSpeed = length(localWind);
    vec3 windDir = (windSpeed > 1.0e-4)
        ? (localWind / windSpeed)
        : vec3(1.0, 0.0, 0.15);
    float windResponse = clamp(sky.dustWarp.z, 0.0, 4.0);
    // Calm air keeps faint ground dust; strong wind lifts more of it.
    float windGain = mix(0.2, 1.0,
        smoothstep(0.0, 1.0,
            clamp(windSpeed * windResponse * 0.12, 0.0, 1.0)));
    float windStreak = clamp(windSpeed * windResponse * 0.1, 0.0, 1.0);

    float noiseScale = max(sky.dustShape.z, 1.0e-4); // 1/m
    float coverage = clamp(sky.dustShape.y, 0.0, 1.0);
    int octaves = clamp(int(sky.dustShape.w + 0.5), 1, 6);
    float warpAmount = clamp(sky.dustWarp.x, 0.0, 4.0);
    float turbulenceMix = clamp(sky.dustWarp.y, 0.0, 1.0);
    float animTime = windTime * max(sky.dustWarp.w, 0.0);
    int steps = clamp(int(sky.dustMode.y + 0.5), 8, 64);

    // Coverage remap edges for the noise field (edge1 > edge0 so the
    // smoothstep stays well-defined; coverage 0 yields no dust).
    float edge0 = 1.0 - coverage * 0.9;
    float edge1 = edge0 + 0.35;

    // Lighting: neutral dark ambient blended with the sky and scaled by day,
    // plus a sun forward-scattering lobe; the dust stays faintly readable at
    // night through the ambient floor.
    vec3 sun = sunDir;
    float sunLen = length(sun);
    if (!(sunLen > 1.0e-6) || isinf(sunLen)) {
        sun = vec3(0.0, 1.0, 0.0);
    } else {
        sun /= sunLen;
    }
    float day = clamp(dayFactor, 0.0, 1.0);
    vec3 dustColor = max(sky.dustColor.rgb, vec3(0.0));
    float brightness = max(sky.dustMaterial.y, 0.0);
    vec3 darkAmbient = vec3(0.055, 0.06, 0.075);
    vec3 ambient = mix(darkAmbient, max(skyRadiance, vec3(0.0)), 0.65) *
                   (0.35 + 0.65 * day);
    float forward = 0.45 +
        0.55 * pow(max(dot(rd, sun), 0.0), 4.0);
    vec3 directScatter = vec3(1.0, 0.96, 0.88) * (forward * day * 1.1);
    // Moonlight forward scattering through the dust/fog layer (reuses the
    // derived lunar radiance; zero for New Moon/disabled/below horizon).
    if (sky.moonLightColor.w > 0.5) {
        vec3 moonDir = normalize(sky.moonDirection);
        float moonForward = 0.45 +
            0.55 * pow(max(dot(rd, moonDir), 0.0), 4.0);
        directScatter += max(sky.moonLightColor.rgb, vec3(0.0)) *
                         (moonForward * 1.25);
    }
    vec3 scatterColor = dustColor * brightness * (ambient + directScatter);

    // Front-to-back march with a per-pixel dither on the start offset to break
    // up slice banding without temporal noise.
    float dither = clamp(sdfHash(vec3(gl_FragCoord.xy * 0.61, 13.7)),
                         0.0, 0.999);
    float dt = (t1 - t0) / float(steps);
    vec3 accum = vec3(0.0);
    float trans = 1.0;

    // Compile-time bound 64; the live step count is clamped to 8..64 above.
    for (int i = 0; i < 64; ++i) {
        if (i >= steps) break;
        if (trans < 0.02) break;
        float t = t0 + dt * (float(i) + dither);
        vec3 p = origin + rd * t;
        float h = clamp((p.y - base) / height, 0.0, 1.0);
        // Soft ground fade and wispy top fade (zero at h = 1).
        float heightProfile = smoothstep(0.0, 0.08, h) *
                              pow(max(1.0 - h, 0.0), 1.35);
        if (!(heightProfile > 0.0)) continue;

        // Bulk advection from host-integrated shared-wind drift (metres),
        // relative height above the slab base, then wind-aligned stretching.
        vec3 q = vec3(p.x - sky.dustWind.x,
                      p.y - base,
                      p.z - sky.dustWind.y) * noiseScale;
        q -= windDir * (dot(q, windDir) * 0.45 * windStreak);
        q = dustDomainWarp(q, animTime, warpAmount);

        // Combined signed FBM + turbulence in one octave loop: one sdfNoise
        // sample per octave, bounded by the compile-time limit of 6.
        float fbmSigned = 0.0;
        float turbulence = 0.0;
        float norm = 0.0;
        float frequency = 1.0;
        float amplitude = 1.0;
        for (int o = 0; o < 6; ++o) {
            if (o >= octaves) break;
            float n = sdfNoise(q * frequency) * 2.0 - 1.0;
            fbmSigned += n * amplitude;
            turbulence += abs(n) * amplitude;
            norm += amplitude;
            frequency *= 2.0;
            amplitude *= 0.5;
        }
        float invNorm = 1.0 / max(norm, 1.0e-6);
        float fbm01 = clamp(fbmSigned * invNorm * 1.5 + 0.5, 0.0, 1.0);
        float turb01 = clamp(turbulence * invNorm * 1.6, 0.0, 1.0);
        float field = mix(fbm01, turb01, turbulenceMix);
        float shape = smoothstep(edge0, edge1, field);

        // Extinction in 1/m: density 0.35 with shape/profile/windGain = 1
        // gives sigma = 0.21 1/m (base coefficient 0.6 per unit density).
        float sigma = shape * heightProfile * windGain * density * 0.6;
        float a = 1.0 - exp(-sigma * dt);
        accum += scatterColor * (a * trans);
        trans *= 1.0 - a;
    }

    return vec4(accum, clamp(1.0 - trans, 0.0, 1.0));
}

#endif // DUST_GLSL
