#ifndef AURORA_GLSL
#define AURORA_GLSL

// Aurora curtains as an IFS (iterated function system) fractal, after Inigo
// Quilez's "IFS fractals" article (https://iquilezles.org/articles/ifsfractals/):
// a chaos game over four affine contractions produces a bounded fractal orbit
// (the "flame"), a nonlinear twist warps it into drapery, and an address in
// [0,1] carried through the same iterations colours each orbit point. The sky
// evaluates the fractal ONCE per pixel as a set of anisotropic splats around
// the orbit, so what you see is the attractor of the IFS drawn in
// azimuth/elevation space instead of an fBm noise field.
//
// Requires the canonical `SkyUniform sky` block to be declared first
// (includes/weather/SkyView.glsl after SceneBindings.glsl). Fields read:
// auroraEnabled, auroraIntensity, auroraColorLow/High, auroraCoverage,
// auroraHeight, auroraSpeed, auroraTwist, auroraIterations, auroraGlow and
// auroraTime. Reuses the engine's PCG hash (noise/Perlin.glsl) for the
// deterministic transform sequence.
#include "../noise/Perlin.glsl"

// Local pi (prefixed so the include cannot clash with a consumer's PI).
const float AURORA_PI = 3.14159265358979323846;
const float AURORA_TWO_PI = 6.28318530717958647692;
// Hard upper bound of the chaos game. The live (CPU-clamped) iteration count is
// sky.auroraIterations; 48 keeps the loop constant-bounded for every driver
// while allowing dense curtains. The first AURORA_BURN_IN steps only settle
// the orbit onto the attractor and are not splatted.
const int AURORA_MAX_ITERATIONS = 48;
const int AURORA_BURN_IN = 4;

// Radiance of the aurora along a view direction.
//   dir      : normalized world-space view direction (Y up)
//   nightMask: 0..1 night weight (1 - dayFactor). Aurora is invisible by day.
// Returns vec3(0) when the aurora is disabled, the view is below the horizon or
// the night mask is zero, so an aurora-free sky stays bit-identical.
vec3 auroraRadiance(vec3 dir, float nightMask) {
    if (sky.auroraEnabled == 0u || sky.auroraIntensity <= 0.0 ||
        nightMask <= 0.001 || dir.y <= 0.0) {
        return vec3(0.0);
    }

    const int count = clamp(int(sky.auroraIterations), 8, AURORA_MAX_ITERATIONS);
    // Global sky clock (SkySphere::setCloudTime) scaled by the authored speed;
    // the curtains freeze when auroraSpeed is 0 instead of popping.
    const float time = sky.auroraTime * max(sky.auroraSpeed, 0.0);

    // Pixel position in the same azimuth/elevation space the orbit lives in.
    // Azimuth drifts with time and takes a gentle elevation-linked wave warp, so
    // the curtain sways instead of sliding rigidly.
    const float el = asin(clamp(dir.y, -1.0, 1.0));
    const float az = atan(dir.z, dir.x) - time * 0.06
                   + 0.03 * sin(el * 5.0 + time * 0.4);

    // ── Chaos game ──
    // The transform sequence is a per-iteration hash of the step index only, so
    // it is identical for every pixel: the orbit is one fixed set of points that
    // all pixels sample, not per-pixel noise. The twist phase additionally
    // animates per step, which makes individual drapery folds ripple.
    vec2 p = vec2(0.05, -0.10);
    float address = 0.5;
    vec3 accum = vec3(0.0);
    float weight = 0.0;

    // Address colouring: `address` is recombined with the chosen transform id
    // each step (base-4 digit accumulation). Neighbouring orbit points therefore
    // inherit nearby addresses and the curtain gets coherent colour bands
    // instead of random per-point noise.
    for (int i = 0; i < AURORA_MAX_ITERATIONS; i++) {
        if (i >= count) break;

        // Transform selection, deterministic per step: thresholds proportional
        // to the four affine determinants (~0.26, 0.274, 0.264, 0.22), so the
        // orbit visits the pieces in proportion to their area.
        const float sel = uintToUnitFloat(pcgHash(uint(i) + 0x9E3779B9u));
        const int k = sel < 0.2767 ? 0 : (sel < 0.5332 ? 1 : (sel < 0.8030 ? 2 : 3));

        // Four affine maps (column-major: x' = a*x + b*y + e, y' = c*x + d*y + f).
        // k0 is an axis-aligned squash; k1 is a rotated squash; k2/k3 add the
        // shear that folds the attractor into curtain-like filaments.
        vec2 q;
        if (k == 0) {
            q = vec2(0.50 * p.x - 0.55, 0.52 * p.y - 0.35);
        } else if (k == 1) {
            q = vec2(0.50 * p.x + 0.12 * p.y + 0.55,
                     -0.12 * p.x + 0.52 * p.y - 0.35);
        } else if (k == 2) {
            q = vec2(0.42 * p.x - 0.25 * p.y - 0.10,
                     0.25 * p.x + 0.48 * p.y + 0.55);
        } else {
            q = vec2(0.40 * p.x + 0.22 * p.y + 0.12,
                     -0.20 * p.x + 0.44 * p.y - 0.65);
        }
        p = q;

        // Nonlinear twist: the rotation angle depends on the orbit position and
        // on a per-step animated phase, which bends straight filaments into the
        // vertical drapery folds of a real aurora.
        const float twistAngle = sky.auroraTwist
                               * (1.8 * p.x + 0.65 * sin(time * 0.7 + float(i) * 0.9));
        const float ct = cos(twistAngle);
        const float st = sin(twistAngle);
        p = mat2(ct, st, -st, ct) * p;

        // Address update in [0,1]: append the transform id as the next base-4
        // digit and keep only the fraction, so the colour identity of the branch
        // survives down the orbit.
        address = fract(address * 0.25 + 0.25 * (float(k) + 0.5));

        // Burn-in: the first steps only converge onto the attractor from the
        // arbitrary start point; splatting them would draw the transient.
        if (i < AURORA_BURN_IN) continue;

        // Orbit -> sky angles. The horizontal span (2.4 rad) and vertical span
        // (0.45 rad around 0.5 rad elevation) match the visible aurora oval.
        const float azOrbit = p.x * 2.4;
        const float elOrbit = p.y * 0.45 + 0.5;

        // Wrap the azimuth delta to (-PI, PI] so the seam at the +/-PI back of
        // the sky disappears (a plain delta would fold a splat across the seam).
        float du = azOrbit - az;
        du = mod(du + AURORA_PI, AURORA_TWO_PI) - AURORA_PI;
        const float dv = elOrbit - el;

        // Anisotropic streak kernel: narrow across the curtain, tall along it,
        // so each splat reads as a vertical ray. The wide inverse-distance halo
        // adds the soft glow that bleeds between rays.
        const float dx = du / 0.055;
        const float dy = dv / 0.45;
        const float core = exp(-dx * dx - dy * dy);
        const float halo = sky.auroraGlow / (1.0 + dx * dx * 0.35 + dy * dy * 0.15);
        const float w = core + 0.35 * halo;

        const vec3 colour = mix(sky.auroraColorLow, sky.auroraColorHigh,
                                clamp(0.25 + 0.55 * address + 0.35 * el, 0.0, 1.0));
        accum += colour * w;
        weight += w;
    }

    // Keep total brightness independent of the authored detail: fewer splats
    // spread over the same curtain would otherwise dim it. 28 = the default
    // count minus the burn-in, so the default is 1.0.
    accum *= 28.0 / float(max(count - AURORA_BURN_IN, 1));

    // Coverage: raise the threshold so sparse orbits (low coverage) only show
    // the dense curtain filaments, and normalise so coverage 1 is unfiltered.
    const float coverage = clamp(sky.auroraCoverage, 0.0, 1.0);
    const float density = max(weight - (1.0 - coverage) * 0.6, 0.0)
                        / max(coverage, 0.05);

    // Display-referred tuning: the chaotic kernels overlap, so the raw splat sum
    // is HDR. 0.25 keeps the default curtain clearly above the (very dark)
    // night sky while only the hottest knots clip in the 8-bit target.
    vec3 radiance = accum * (density * sky.auroraIntensity * 0.25);

    // Horizon fade kills the splats that land below/at the skyline; the top fade
    // ends the curtain at the authored auroraHeight (dir.y) so the band sits in
    // the sky rather than covering the zenith.
    const float top = max(sky.auroraHeight, 0.05);
    radiance *= smoothstep(0.0, 0.08, dir.y);
    radiance *= 1.0 - smoothstep(top * 0.72, top, dir.y);
    return radiance * nightMask;
}

#endif // AURORA_GLSL
