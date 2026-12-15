#ifndef AURORA_VARIANTS_GLSL
#define AURORA_VARIANTS_GLSL

// Procedural aurora variants (types 1..4) dispatched by Aurora.glsl:
//   1 = RidgedNoise        elongated ridged-fBm vertical curtains/rays
//   2 = Plasma             layered sine plasma bands/ribbons + curtain ribs
//   3 = PlasmaVortex       swirling spiral/ring plasma around the upper sky
//   4 = VerticalVolumetric 12-step ray-marched vertical-curtain volume
//
// Pure sky-fragment functions: no descriptor bindings, textures, compute
// passes or screen-space inputs, so the on-screen dome and the equirectangular
// reflection probe agree for the same view direction. All functions read the
// canonical `SkyUniform sky` block, which must already be declared before this
// file is included; `AuroraIfs.glsl` (and `noise/Perlin.glsl` through it) is
// pulled in with its include guard so this file is self-contained after the
// `sky` declaration and `AuroraIfs.glsl`.
//
// Every variant consumes the shared aurora controls:
//   auroraColorLow/High  linear RGB gradients
//   auroraIntensity      radiance multiplier
//   auroraCoverage       0..1 density threshold (0 = none, 1 = full)
//   auroraHeight         dir.y top fade (clamped >= 0.05)
//   auroraSpeed/time     time = auroraTime * max(auroraSpeed, 0) (passed by caller)
//   auroraTwist          0..4 warp/turbulence
//   auroraGlow           0..1 soft halo blend
// `auroraIterations` is IFS-only and is not read here.
#include "AuroraIfs.glsl"

// Shared horizon fade (smoothstep(0, 0.08, dir.y)) and elevation top fade
// ending at sky.auroraHeight, identical to the IFS sampler contract.
float auroraShapeFade(float dirY) {
    const float top = max(sky.auroraHeight, 0.05);
    return smoothstep(0.0, 0.08, dirY)
         * (1.0 - smoothstep(top * 0.72, top, dirY));
}

// Coverage threshold on a field in [0, 1]: coverage 0 gives no core (threshold
// 1.0, above the field range), coverage 1 gives the softest threshold (0.08).
float auroraCoverageCore(float field, float coverage) {
    const float c = clamp(coverage, 0.0, 1.0);
    const float threshold = 1.0 - 0.92 * c;
    return smoothstep(threshold, threshold + 0.18, field);
}

// Wider same-threshold falloff feeding the auroraGlow halo; gated to zero at
// coverage 0 so a disabled/empty coverage does not leak a halo.
float auroraCoverageHalo(float field, float coverage) {
    const float c = clamp(coverage, 0.0, 1.0);
    const float threshold = 1.0 - 0.92 * c;
    const float halo = smoothstep(threshold, threshold + 0.42, field);
    return halo * smoothstep(0.0, 0.08, c);
}

// Adds the soft halo outside the core up to 55% of the halo field at glow 1;
// glow 0 leaves the core untouched.
float auroraGlowBlend(float core, float halo, float glow) {
    return core + 0.55 * clamp(glow, 0.0, 1.0) * max(halo - core, 0.0);
}

// Ridged fBm in [0, 1]: each octave is (1 - |perlinNoise3D|)^2 with amplitude
// halving and frequency doubling, normalised by the amplitude sum. Called
// with literal octave counts (1..4) so the loop bound stays constant (4).
float auroraRidgedFbm(vec3 p, int octaves) {
    float sum = 0.0;
    float amp = 0.5;
    float freq = 1.0;
    float norm = 0.0;
    for (int i = 0; i < 4; ++i) {
        if (i >= octaves) {
            break;
        }
        const float n = perlinNoise3D(p * freq);
        float ridge = 1.0 - abs(n);
        ridge *= ridge;
        sum += ridge * amp;
        norm += amp;
        amp *= 0.5;
        freq *= 2.0;
    }
    return clamp(sum / max(norm, 1e-4), 0.0, 1.0);
}

// Type 1: RidgedNoise. Elongated vertical ridged-fBm curtains with sharp
// bright crests plus high-horizontal-frequency vertical rays, coloured from
// auroraColorLow (low/elevation edge) to auroraColorHigh (high crests).
vec3 auroraRidgedNoise(vec3 dir, float time, float nightMask) {
    const float fade = auroraShapeFade(dir.y);
    if (fade <= 0.0) {
        return vec3(0.0);
    }
    const float top = max(sky.auroraHeight, 0.05);
    const float twist = clamp(sky.auroraTwist, 0.0, 4.0);
    const float elev = clamp(dir.y, 0.0, 1.0);
    const float relElev = clamp(dir.y / top, 0.0, 1.0);
    // Horizontal direction coordinates: continuous across the equirect seam.
    const vec2 h = dir.xz;

    // Slow drift plus two Perlin domain-warp taps; twist widens the fold.
    const vec3 drift = vec3(time * 0.045, -time * 0.035, time * 0.055);
    const vec3 q0 = vec3(h.x * 1.9, elev * 1.15, h.y * 1.9);
    const float warpX = perlinNoise3D(q0 * 0.85 + drift + vec3(4.1, 7.3, 1.9));
    const float warpZ = perlinNoise3D(q0 * 0.85 + drift * 1.25 + vec3(-8.6, 2.7, 11.4));
    const float warpGain = 0.35 + 0.28 * twist;
    const vec3 q = vec3(
        q0.x + warpX * warpGain,
        q0.y + sin(q0.x * 3.4 + q0.z * 2.3 + time * 0.35) * 0.12 * twist,
        q0.z + warpZ * warpGain);

    // Broad folded curtain sheet (low horizontal frequency, slowly varying
    // along elevation) and fine vertical rays (high horizontal frequency,
    // stretched vertically so the streaks run up the curtain).
    const float sheet = auroraRidgedFbm(
        vec3(q.x * 1.35, q.y * 0.42 + time * 0.05, q.z * 1.35), 4);
    const float rays = auroraRidgedFbm(
        vec3(q.x * 5.8, q.y * 0.55 - time * 0.17, q.z * 5.8), 2);
    const float crest = pow(sheet, 2.0);
    const float rayCrest = pow(rays, 2.5);
    const float field = clamp(crest * mix(0.38, 1.0, rayCrest) * 1.45,
                              0.0, 1.0);

    const float core = auroraCoverageCore(field, sky.auroraCoverage);
    const float halo = auroraCoverageHalo(field, sky.auroraCoverage);
    const float density = auroraGlowBlend(core, halo, sky.auroraGlow);

    // Address colouring: crest amplitude drives the address, biased upward by
    // elevation so low curtains are green and high crests violet.
    const float address = clamp(0.55 * sheet + 0.45 * rayCrest, 0.0, 1.0);
    const float colourT = clamp(0.12 + 0.5 * address + 0.38 * relElev,
                                0.0, 1.0);
    const vec3 colour = mix(sky.auroraColorLow, sky.auroraColorHigh, colourT);
    return colour * (density * 0.48 * max(sky.auroraIntensity, 0.0)
                     * fade * nightMask);
}

// Type 2: Plasma Curtain. Smooth flowing plasma ribbons from layered sine
// fields with domain warping, sharpened into crisp curtains, with visible
// vertical curtain ribs and colour banding along the ribbons.
vec3 auroraPlasmaCurtain(vec3 dir, float time, float nightMask) {
    const float fade = auroraShapeFade(dir.y);
    if (fade <= 0.0) {
        return vec3(0.0);
    }
    const float top = max(sky.auroraHeight, 0.05);
    const float twist = clamp(sky.auroraTwist, 0.0, 4.0);
    const float elev = clamp(dir.y, 0.0, 1.0);
    const float relElev = clamp(dir.y / top, 0.0, 1.0);
    const vec2 h = dir.xz;
    const float flow = time * 0.13;

    // Layered sine domain warp (cheap, direction-continuous, no azimuth seam).
    const vec2 w = vec2(
        sin(h.y * 3.1 + h.x * 1.3 + flow * 0.8 + elev * 4.2)
            + 0.5 * sin(h.y * 6.9 - flow * 1.15 + 1.7),
        cos(h.x * 2.7 - h.y * 1.1 - flow * 0.65 + elev * 3.4)
            + 0.5 * sin(h.x * 6.1 + flow * 0.95 + 0.4));
    const vec2 p = h + w * (0.06 + 0.085 * twist)
                 + vec2(flow * 0.04, -flow * 0.03);

    // Two cross-flowing plasma ribbon fields.
    const float bandA = sin(p.x * 5.5 + p.y * 2.1
                          + 1.4 * sin(p.y * 4.0 + flow)
                          + flow * 0.9 + elev * 3.0);
    const float bandB = sin(p.x * 3.0 - p.y * 4.6
                          - 1.1 * sin(p.x * 3.3 - flow * 1.2)
                          + elev * 5.5 - flow * 0.7);
    const float ribbon = 0.5 + 0.5 * (0.62 * bandA + 0.38 * bandB);
    const float plasma = smoothstep(0.18, 0.88, ribbon);

    // Vertical curtain ribs: sharp striations across the ribbons, swayed by
    // elevation and twist.
    const float ribPhase = p.x * 27.0 + p.y * 15.0
                         + 2.4 * sin(p.y * 9.0 + flow * 1.4)
                         + twist * 1.25 * sin(p.x * 4.0 + p.y * 6.0 + flow * 0.7)
                         + elev * 2.0;
    const float ribs = pow(0.5 + 0.5 * sin(ribPhase), 3.0);

    const float field = clamp(plasma * mix(0.34, 1.0, ribs) * 1.4,
                              0.0, 1.0);
    const float core = auroraCoverageCore(field, sky.auroraCoverage);
    const float halo = auroraCoverageHalo(field, sky.auroraCoverage);
    const float density = auroraGlowBlend(core, halo, sky.auroraGlow);

    // Colour banding from the ribbon phase, elevation and rib phase.
    const float colourT = clamp(0.1 + 0.42 * plasma + 0.34 * relElev
                              + 0.12 * bandA + 0.12 * ribs, 0.0, 1.0);
    const vec3 colour = mix(sky.auroraColorLow, sky.auroraColorHigh, colourT);
    return colour * (density * 0.55 * max(sky.auroraIntensity, 0.0)
                     * fade * nightMask);
}

// Type 3: Plasma Vortex. Swirling spiral arms and a swirling ring around the
// upper sky, plus counter-wound inner plasma and radial bands. The azimuth is
// only consumed through integer multiples of sin/cos, so it is continuous
// across the equirect azimuth seam; the polar singularity at the zenith is
// faded out.
vec3 auroraPlasmaVortex(vec3 dir, float time, float nightMask) {
    const float fade = auroraShapeFade(dir.y);
    if (fade <= 0.0) {
        return vec3(0.0);
    }
    const float top = max(sky.auroraHeight, 0.05);
    const float twist = clamp(sky.auroraTwist, 0.0, 4.0);
    const float relElev = clamp(dir.y / top, 0.0, 1.0);

    // World-anchored vortex axis in the forward/upper sky (elevation ~24 deg).
    const vec3 axis = normalize(vec3(0.0, 0.42, -1.0));
    const vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), axis));
    const vec3 up = cross(axis, right);
    const float toward = dot(dir, axis);
    const vec2 q = vec2(dot(dir, right), dot(dir, up)) / max(toward, 0.18);
    const float r = length(q);
    const float theta = atan(q.y, q.x + 1e-5);
    const float spin = time * 1.15;
    const float vortexFade = smoothstep(0.10, 0.52, toward)
                           * exp(-r * r * 0.55);

    // Counter-wound spiral arms plus a faint outer ring; twist warps the arms.
    const float spiralWarp = twist * 0.55 * sin(3.0 * theta + r * 4.0 - spin * 0.4)
                          + twist * 0.35 * sin(r * 7.0 + spin * 0.3);
    const float armPhase = 2.0 * theta + 5.5 * r - spin + spiralWarp;
    const float arms = pow(0.5 + 0.5 * sin(armPhase), 2.4);
    const float arm2Phase = 4.0 * theta - 3.2 * r + spin * 0.65
                          - spiralWarp * 0.7;
    const float arms2 = pow(0.5 + 0.5 * sin(arm2Phase), 3.0);
    const float ringD = (r - 0.95) / 0.22;
    const float ring = exp(-ringD * ringD);
    const float field = clamp(
        vortexFade * (0.72 * arms + 0.34 * arms2 + 0.16 * ring) * 1.35,
        0.0, 1.0);

    const float core = auroraCoverageCore(field, sky.auroraCoverage);
    const float halo = auroraCoverageHalo(field, sky.auroraCoverage);
    const float density = auroraGlowBlend(core, halo, sky.auroraGlow);

    const float colourT = clamp(
        0.08 + 0.40 * arms + 0.25 * arms2 + 0.35 * relElev, 0.0, 1.0);
    const vec3 colour = mix(sky.auroraColorLow, sky.auroraColorHigh, colourT);
    return colour * (density * 0.55 * max(sky.auroraIntensity, 0.0)
                     * fade * nightMask);
}

// Type 4: Vertical Volumetric. A true 12-step constant-bound ray march along
// the view direction through a shell of anisotropic 3D vertical-curtain
// density: folded sheets stretched along Y plus sharp vertical pillars, with
// front-to-back emission accumulation, transmittance extinction and glow-fed
// soft density. One perlinNoise3D sample per step (12 per pixel).
vec3 auroraVerticalVolumetric(vec3 dir, float time, float nightMask) {
    const float fade = auroraShapeFade(dir.y);
    if (fade <= 0.0) {
        return vec3(0.0);
    }
    const float top = max(sky.auroraHeight, 0.05);
    const float twist = clamp(sky.auroraTwist, 0.0, 4.0);
    const float coverage = sky.auroraCoverage;
    const float glow = sky.auroraGlow;

    // Constant-bound march through the curtain shell.
    const float t0 = 0.26;
    const float t1 = 1.75;
    const float dt = (t1 - t0) / 12.0;

    vec3 accum = vec3(0.0);
    float trans = 1.0;
    for (int i = 0; i < 12; ++i) {
        const float t = t0 + (float(i) + 0.5) * dt;
        const vec3 p = dir * t;

        // Fold the horizontal coordinate along elevation and twist so the
        // vertical sheets sway like hanging curtains.
        const float sway = sin(p.y * 3.0 + time * 0.35) * (0.22 + 0.30 * twist)
                         + 0.12 * twist * sin(p.y * 6.0 - time * 0.2);
        const vec3 q = vec3(p.x * 2.8 + sway + p.z * 0.45,
                            p.y * 0.48 + time * 0.04,
                            p.z * 2.8 - sway * 0.6 + p.x * 0.35);

        // Sharp ridged sheet, stretched vertically, plus fine vertical pillars.
        const float n = perlinNoise3D(q + vec3(3.7, 1.1, -6.4));
        const float fold = clamp(1.0 - abs(n), 0.0, 1.0);
        const float crest = pow(fold, 2.2);

        const float pillarPhase = p.x * 24.0 + p.z * 17.0
                                + 2.0 * sin(p.y * 2.4 + time * 0.3)
                                + 1.2 * twist * sin(p.x * 3.0 + p.z * 4.0 + time * 0.2);
        const float pillars = pow(0.5 + 0.5 * sin(pillarPhase), 4.0);

        // Vertical band profile inside the authored height: fade in above the
        // horizon, taper toward top (plus the shared direction-space top fade).
        const float alt = clamp(p.y / top, 0.0, 1.0);
        const float verticalProfile = smoothstep(0.0, 0.12, alt)
                                    * (1.0 - smoothstep(0.55, 1.0, alt));

        const float field = clamp(crest * mix(0.22, 1.0, pillars)
                                * verticalProfile * 1.55, 0.0, 1.0);

        const float core = auroraCoverageCore(field, coverage);
        const float halo = auroraCoverageHalo(field, coverage);
        const float density = auroraGlowBlend(core, halo, glow);

        const float colourT = clamp(0.10 + 0.40 * crest + 0.36 * alt
                                  + 0.12 * pillars, 0.0, 1.0);
        const vec3 colour = mix(sky.auroraColorLow, sky.auroraColorHigh, colourT);

        const float sigma = density * 3.0;
        const float a = 1.0 - exp(-sigma * dt);
        accum += trans * colour * (a * 0.38);
        trans *= 1.0 - a;
        if (trans < 0.02) {
            break;
        }
    }
    return accum * max(sky.auroraIntensity, 0.0) * fade * nightMask;
}

#endif // AURORA_VARIANTS_GLSL
