#ifndef ATMOSPHERIC_SDF_GLSL
#define ATMOSPHERIC_SDF_GLSL

// ── Atmospheric SDF weather mode ────────────────────────────────────────────
// Raymarches an infinite / distance-faded field of brush SDF primitives placed
// by one of three configurable positioning systems and composites it in the
// final post pass before the scene atmosphere. The primitive shapes come from
// the exact same include the brush preview and octree/brush field use
// (../brush/BrushSdfPrimitives.glsl), driven by the sky.atmSdf* fields in the
// canonical SkyUniform block (weather/AtmosphericSdfSettings).
//
// Placement comes from integer lattice cells of size `spacing`. Every cell
// owns one repetition center at
//     (vec3(c) + offset(c) * jitter) * spacing
// where offset(c) is in [-1, 1]^3 and comes from:
//   * positionMode 0 (default): 3D Fibonacci/golden-ratio low-discrepancy
//     sequence, no rg... dependency (the original look);
//   * positionMode 1: procedural blue-noise offsets from interleaved gradient
//     noise (IGN) projections of the cell lattice, no texture lookup;
//   * positionMode 2: 3D Perlin FBM offsets sampled at the cell coordinate
//     (`fbmFrequency` cells^-1, `fbmOctaves`, `seed`), using noise/Perlin.glsl.
// Jitter is clamped to <= 0.25, so every center stays within +/-0.25 cells of
// its lattice point, and the 2x2x2 cells around the floor cell are the
// candidate neighborhood for the ray point. A shape whose bound radius exceeds
// about half the spacing can extend beyond that neighborhood and be clipped;
// keep `spacing` comfortably larger than the shape's conservative bound radius.
//
// Optional motion (both disabled by default, `sky.atmSdfMotion`):
//   * Wind-driven positions (`atmSdfMotion.x`): each cell samples the shared
//     wind velocity field `windSVF(cellCenter, time)` — the same ambient
//     vector-valued 3D Perlin fBm + Rankine tornado field used by vegetation,
//     clouds, dust and wind trails. There is no authored mean flow: the local
//     fBm vector IS the wind direction. The cell offset blends toward
//     `normalize(wind) * jitter` by `windMix = clamp(|wind| / 8, 0, 1)`:
//         offset' = offset * (1 - 0.5 * windMix)
//                 + normalize(wind) * jitter * 0.5 * windMix
//     Per-axis magnitude stays <= jitter <= 0.25, so the 2x2x2 candidate
//     neighborhood stays valid while cell positions visibly drift with the
//     live wind direction (which itself evolves with the wind clock).
//   * Organic rotation (`atmSdfMotion.y`): instead of the uniform world-Y
//     spin, every repetition gets its own smoothly tumbling quaternion from
//     `atmosphericSdfOrganicQuat`: a 3D Perlin-noise axis evaluated at the
//     cell coordinate plus a slow time drift, a deterministic per-cell phase
//     and rate, and the angular speed `organicSpin` (`rotationSpeed` when
//     non-zero, otherwise an intrinsic 0.5 rad/s). Composed on the authored
//     base rotation per cell.
// Infinite repetition keeps every cell; distance-fade mode gives each cell a
// deterministic per-cell density fade between fadeStart and fadeEnd relative
// to the camera, driven by a cheap priority hash, so shapes disappear smoothly
// with distance without temporal popping.
//
// Documented approximations / limitations:
//   * sdfType 10 (SVG extrusion) is CPU-only: exactly like the brush preview,
//     this mode renders the tapered-capsule fallback using the packed
//     primitive parameters.
//   * The conservative world bound radius (atmSdfColor.w / boundRadius) prunes
//     whole cells with a sphere test; a radius smaller than the true shape
//     extent can clip shapes, and shapes larger than ~half of `spacing` can
//     spill outside the 2x2x2 candidate neighborhood and be clipped there too.
//   * Perlin FBM positioning evaluates 3 scalar fBm fields per candidate cell
//     per ray-march step (octaves scale the cost); lower Steps/octaves if the
//     frame budget is tight. Blue-noise and Fibonacci are pure arithmetic.
//   * Wind-driven positions sample windSVF once per candidate cell per
//     ray-march step; organic rotation evaluates 3 single-octave Perlin taps
//     per candidate cell per step. Both are off by default; lowering Steps
//     reduces their cost when enabled.
//   * Blue-noise mode is a procedural blue-noise-like hash (IGN), not a
//     precomputed blue-noise texture.
//   * Ray steps use a conservative 0.7 SDF factor; thin shapes can be stepped
//     over at large distances, so the march trades accuracy for the bounded
//     step count.
//
// Requires: the canonical `sky` SkyUniform block (set=0 binding=6 in the scene
// set, binding=21 in the post-process set), noise/Perlin.glsl for FBM mode and
// the shared wind field (WindField.glsl, set=0 binding=27) for wind-driven
// positions.

#include "../brush/BrushSdfPrimitives.glsl"
#include "../noise/Perlin.glsl"
#include "WindField.glsl"

// Quaternion product in xyzw order (a applied after b: rotate by b, then a).
vec4 atmosphericSdfQuatMul(vec4 a, vec4 b) {
    return vec4(a.w * b.xyz + b.w * a.xyz + cross(a.xyz, b.xyz),
                a.w * b.w - dot(a.xyz, b.xyz));
}

bool atmosphericSdfFinite4(vec4 v) {
    return !(any(isnan(v)) || any(isinf(v)));
}

bool atmosphericSdfFinite3(vec3 v) {
    return !(any(isnan(v)) || any(isinf(v)));
}

bool atmosphericSdfFiniteSettings() {
    return atmosphericSdfFinite4(sky.atmSdfMode) &&
           atmosphericSdfFinite4(sky.atmSdfLayout) &&
           atmosphericSdfFinite4(sky.atmSdfMaterial) &&
           atmosphericSdfFinite4(sky.atmSdfColor) &&
           atmosphericSdfFinite4(sky.atmSdfScale) &&
           atmosphericSdfFinite4(sky.atmSdfRotation) &&
           atmosphericSdfFinite4(sky.atmSdfPrimitive0) &&
           atmosphericSdfFinite4(sky.atmSdfPrimitive1) &&
           atmosphericSdfFinite4(sky.atmSdfExtras) &&
           atmosphericSdfFinite4(sky.atmSdfMotion);
}

// Interleaved gradient noise (Jimenez): a cheap procedural blue-noise-like
// dither pattern used for the blue-noise positioning mode.
float atmosphericSdfIgn(vec2 uv) {
    return fract(52.9829189 * fract(dot(uv, vec2(0.06711056, 0.00583715))));
}

// Blue-noise positioning: project the 3D cell lattice onto three rotated 2D
// IGN planes (one per offset axis), offset by seed and channel so each axis has
// a distinct high-frequency pattern. Returns a value in [0,1).
float atmosphericSdfBlueNoise(ivec3 cell, int channel, float seed) {
    vec3 f = vec3(cell) + vec3(seed * 0.137, seed * 0.293, seed * 0.419);
    vec2 uv;
    if (channel == 0) {
        uv = f.xy;
    } else if (channel == 1) {
        uv = f.yz + vec2(17.31, 41.17);
    } else {
        uv = f.zx + vec2(-29.53, 11.71);
    }
    uv += float(channel) * vec2(73.1, 41.7);
    return atmosphericSdfIgn(uv);
}

// Perlin FBM positioning: three decorrelated scalar fBm fields evaluated at the
// cell coordinate (cell-space frequency, octaves) and clamped to [-1,1]^3.
vec3 atmosphericSdfFbmOffset(ivec3 cell, float seed, float frequency,
                             int octaves) {
    float s = mod(seed, 4096.0);
    vec3 q = vec3(cell) * frequency
           + vec3(s * 0.137, s * 0.293, s * 0.419);
    float nx = fbm(q, octaves, 0.5, 2.0);
    float ny = fbm(q + vec3(17.31, 5.73, 41.17), octaves, 0.5, 2.0);
    float nz = fbm(q + vec3(-29.53, 43.19, 11.71), octaves, 0.5, 2.0);
    return clamp(vec3(nx, ny, nz) * 1.5, vec3(-1.0), vec3(1.0));
}

// Per-cell offset in [-jitter, jitter]^3 for the selected positioning system.
vec3 atmosphericSdfCellOffset(ivec3 cell, int positionMode, float jitter,
                              float seed, float fbmFrequency, int fbmOctaves) {
    vec3 offset;
    if (positionMode == 1) {
        offset = vec3(atmosphericSdfBlueNoise(cell, 0, seed),
                      atmosphericSdfBlueNoise(cell, 1, seed),
                      atmosphericSdfBlueNoise(cell, 2, seed)) * 2.0 - 1.0;
    } else if (positionMode == 2) {
        offset = atmosphericSdfFbmOffset(cell, seed, fbmFrequency,
                                         fbmOctaves);
    } else {
        // Fibonacci / golden-ratio low-discrepancy sequence.
        float fi = float(cell.x) + 57.0 * float(cell.y) +
                   113.0 * float(cell.z) + seed;
        offset = fract(fi * vec3(0.61803398875, 0.75487766625,
                                 0.56984029099)) * 2.0 - 1.0;
    }
    return offset * jitter;
}

// Wind-driven position adjustment: blend the selected positioning offset
// toward the normalized local shared wind velocity at the nominal lattice
// center. `windSVF` = windAmbient(p,t) (3D vector Perlin fBm scaled by the
// wind amplitude, vertical component weighted) + up to 4 Rankine tornadoes.
// The 0.5 factor keeps |offset'| <= jitter <= 0.25 per axis, preserving the
// 2x2x2 candidate cell coverage.
vec3 atmosphericSdfWindOffset(ivec3 cell, vec3 offset, float spacing,
                              float jitter, float time) {
    vec3 wind = windSVF(vec3(cell) * spacing, time);
    if (!atmosphericSdfFinite3(wind)) return offset;
    float speed = length(wind);
    if (!(speed > 1.0e-5) || isinf(speed)) return offset;
    float windMix = clamp(speed / 8.0, 0.0, 1.0);
    vec3 windDir = wind / speed;
    return offset * (1.0 - 0.5 * windMix) +
           windDir * (jitter * 0.5 * windMix);
}

// Per-cell organic rotation quaternion: a smoothly drifting 3D Perlin-noise
// axis plus a deterministic per-cell phase and rate. `spin` is the angular
// rate in rad/s (rotationSpeed when non-zero; 0.5 rad/s at rotationSpeed 0).
vec4 atmosphericSdfOrganicQuat(ivec3 cell, float seed, float time, float spin) {
    vec3 q = vec3(cell) * 0.23 +
             vec3(seed * 0.137, seed * 0.293, seed * 0.419);
    float t = time * 0.15;
    vec3 axis = vec3(
        perlinNoise3D(q + vec3(0.0, 0.0, t)),
        perlinNoise3D(q + vec3(17.31, 5.73, t)),
        perlinNoise3D(q + vec3(-29.53, 43.19, t)));
    float axisLen = length(axis);
    vec3 n = (axisLen > 1.0e-4 && !isinf(axisLen))
        ? axis / axisLen
        : vec3(0.0, 1.0, 0.0);
    vec3 h = hash33(vec3(cell) +
                    vec3(seed * 0.137, seed * 0.293, seed * 0.419));
    float phase = (h.x * 0.5 + 0.5) * 6.28318530717958647692;
    float rate = 0.65 + 0.7 * (h.y * 0.5 + 0.5);
    float halfAngle = 0.5 * (phase + time * spin * rate);
    return vec4(n * sin(halfAngle), cos(halfAngle));
}

// Minimum over the 8 candidate cells around `p` (the floor cell and its +X/+Y/
// +Z neighbors). `ro` is the camera origin for the per-cell distance fade.
// Returns a large value when every cell is faded out so the marcher advances
// past the field instead of registering a false hit. Wind-driven positions
// and organic rotation are opt-in per-cell modifiers.
float atmosphericSdfField(vec3 p, vec3 ro, float spacing, float jitter,
                          int positionMode, float fbmFrequency, int fbmOctaves,
                          bool windDrivenPositions, bool organicRotation,
                          float organicSpin, bool infinite, float fadeStart,
                          float fadeEnd, float boundRadius, vec3 scale,
                          vec4 rot, uint type, vec4 params0, vec4 params1,
                          float seed, float time) {
    ivec3 base = ivec3(floor(p / spacing));
    float best = 1.0e20;

    for (int dx = 0; dx <= 1; ++dx) {
        for (int dy = 0; dy <= 1; ++dy) {
            for (int dz = 0; dz <= 1; ++dz) {
                ivec3 cell = base + ivec3(dx, dy, dz);
                // Scalar cell index used by the per-cell density priority
                // hash; the positioning modes own the center offsets.
                float fi = float(cell.x) + 57.0 * float(cell.y) +
                           113.0 * float(cell.z) + seed;
                vec3 offset = atmosphericSdfCellOffset(
                    cell, positionMode, jitter, seed, fbmFrequency, fbmOctaves);
                if (windDrivenPositions) {
                    offset = atmosphericSdfWindOffset(cell, offset, spacing,
                                                      jitter, time);
                }
                vec3 center = (vec3(cell) + offset) * spacing;

                if (!infinite) {
                    float dCam = length(center - ro);
                    float density = clamp(1.0 - (dCam - fadeStart) /
                                          (fadeEnd - fadeStart), 0.0, 1.0);
                    float priority = fract(fi * 0.41421356237 + 0.5);
                    if (priority > density) continue;
                }

                float dCenter = length(p - center);
                float lowerBound = dCenter - boundRadius;
                if (lowerBound >= best) continue;

                vec4 cellRot = rot;
                if (organicRotation) {
                    vec4 qOrganic = atmosphericSdfOrganicQuat(
                        cell, seed, time, organicSpin);
                    cellRot = atmosphericSdfQuatMul(qOrganic, rot);
                    float rotLen = length(cellRot);
                    if (rotLen > 1.0e-6 && !isinf(rotLen)) cellRot /= rotLen;
                    else cellRot = rot;
                }

                float d = brushPrimitiveAt(p, center, scale, cellRot, type,
                                           params0, params1, 0.0);
                best = min(best, d);
            }
        }
    }
    return best;
}

// Four-tap tetrahedral gradient of the shared field. Returns vec3(0) when the
// gradient is degenerate so the caller can fall back to -rd.
vec3 atmosphericSdfGradient(vec3 p, vec3 ro, float h,
                            float spacing, float jitter, int positionMode,
                            float fbmFrequency, int fbmOctaves,
                            bool windDrivenPositions, bool organicRotation,
                            float organicSpin, bool infinite, float fadeStart,
                            float fadeEnd, float boundRadius, vec3 scale,
                            vec4 rot, uint type, vec4 params0, vec4 params1,
                            float seed, float time) {
    const vec3 k0 = vec3( 1.0, -1.0, -1.0);
    const vec3 k1 = vec3(-1.0, -1.0,  1.0);
    const vec3 k2 = vec3(-1.0,  1.0, -1.0);
    const vec3 k3 = vec3( 1.0,  1.0,  1.0);
    vec3 g = k0 * atmosphericSdfField(p + k0 * h, ro, spacing, jitter,
                                      positionMode, fbmFrequency, fbmOctaves,
                                      windDrivenPositions, organicRotation,
                                      organicSpin, infinite, fadeStart,
                                      fadeEnd, boundRadius, scale, rot, type,
                                      params0, params1, seed, time)
           + k1 * atmosphericSdfField(p + k1 * h, ro, spacing, jitter,
                                      positionMode, fbmFrequency, fbmOctaves,
                                      windDrivenPositions, organicRotation,
                                      organicSpin, infinite, fadeStart,
                                      fadeEnd, boundRadius, scale, rot, type,
                                      params0, params1, seed, time)
           + k2 * atmosphericSdfField(p + k2 * h, ro, spacing, jitter,
                                      positionMode, fbmFrequency, fbmOctaves,
                                      windDrivenPositions, organicRotation,
                                      organicSpin, infinite, fadeStart,
                                      fadeEnd, boundRadius, scale, rot, type,
                                      params0, params1, seed, time)
           + k3 * atmosphericSdfField(p + k3 * h, ro, spacing, jitter,
                                      positionMode, fbmFrequency, fbmOctaves,
                                      windDrivenPositions, organicRotation,
                                      organicSpin, infinite, fadeStart,
                                      fadeEnd, boundRadius, scale, rot, type,
                                      params0, params1, seed, time);
    float gLen = length(g);
    if (!(gLen > 1.0e-8) || isinf(gLen)) return vec3(0.0);
    return g / gLen;
}

// Entry point: raymarches the atmospheric SDF field along the view ray and
// returns rgb + alpha (alpha == 0 when disabled or no hit). `skyRadiance` is
// the sampled sky colour for the ambient term, `sunDir` points toward the sun,
// `dayFactor` is 0 at night / 1 in full day, and `time` drives the world-Y
// rotation spin (atmSdfScale.w rad/s).
vec4 raymarchAtmosphericSdf(vec3 ro, vec3 rd, float maxT, vec3 skyRadiance,
                            vec3 sunDir, float dayFactor, float time) {
    if (sky.atmSdfMode.x < 0.5) return vec4(0.0);
    float opacity = sky.atmSdfMaterial.y;
    if (!(opacity > 0.0)) return vec4(0.0);
    if (!(maxT > 0.0) || isinf(maxT)) return vec4(0.0);
    if (!atmosphericSdfFiniteSettings()) return vec4(0.0);

    float rdLen = length(rd);
    if (!(rdLen > 1.0e-8) || isinf(rdLen)) return vec4(0.0);
    vec3 dir = rd / rdLen;

    float spacing = max(sky.atmSdfLayout.x, 0.01);
    float jitter = clamp(sky.atmSdfLayout.y, 0.0, 0.25);
    float maxDist = min(maxT, max(sky.atmSdfLayout.z, 0.0));
    if (!(maxDist > 0.0)) return vec4(0.0);
    float fadeStart = max(sky.atmSdfLayout.w, 0.0);
    float fadeEnd = max(sky.atmSdfMaterial.x, fadeStart + 0.01);
    int steps = clamp(int(sky.atmSdfMode.w), 16, 128);
    uint type = uint(clamp(sky.atmSdfMode.z, 0.0, 12.0));
    bool infinite = sky.atmSdfMode.y > 0.5;
    float boundRadius = max(sky.atmSdfColor.w, 0.01);
    vec3 scale = sky.atmSdfScale.xyz;
    vec4 params0 = sky.atmSdfPrimitive0;
    vec4 params1 = sky.atmSdfPrimitive1;
    float seed = sky.atmSdfExtras.x;
    int positionMode = int(clamp(sky.atmSdfExtras.y + 0.5, 0.0, 2.0));
    float fbmFrequency = clamp(sky.atmSdfExtras.z, 0.01, 8.0);
    int fbmOctaves = int(clamp(sky.atmSdfExtras.w + 0.5, 1.0, 8.0));
    bool windDrivenPositions = sky.atmSdfMotion.x > 0.5;
    bool organicRotation = sky.atmSdfMotion.y > 0.5;
    vec3 color = max(sky.atmSdfColor.rgb, vec3(0.0));
    float emission = sky.atmSdfMaterial.z;
    float roughness = clamp(sky.atmSdfMaterial.w, 0.0, 1.0);

    // Authored xyzw quaternion, normalized defensively, optionally spun around
    // world Y by the shared clock (qSpin * base applies the spin in world space).
    // Organic rotation replaces that uniform spin with a per-cell quaternion.
    vec4 baseRot = sky.atmSdfRotation;
    float baseLen = length(baseRot);
    if (!(baseLen > 1.0e-6) || isinf(baseLen)) {
        baseRot = vec4(0.0, 0.0, 0.0, 1.0);
    } else {
        baseRot /= baseLen;
    }
    vec4 rot = baseRot;
    float rotationSpeed = sky.atmSdfScale.w;
    float tClock = (isnan(time) || isinf(time)) ? 0.0 : time;
    if (!organicRotation && rotationSpeed != 0.0) {
        float halfAngle = 0.5 * tClock * rotationSpeed;
        vec4 qSpin = vec4(0.0, sin(halfAngle), 0.0, cos(halfAngle));
        rot = atmosphericSdfQuatMul(qSpin, baseRot);
        float rotLen = length(rot);
        rot = (rotLen > 1.0e-6 && !isinf(rotLen)) ? rot / rotLen : baseRot;
    }
    float organicSpin = abs(rotationSpeed) > 1.0e-4 ? rotationSpeed : 0.5;

    float eps = max(0.02, spacing * 0.001);
    float t = 0.0;
    bool hit = false;
    float hitT = 0.0;
    // Compile-time bound 128; the live step count is clamped to 16..128 above.
    for (int i = 0; i < 128; ++i) {
        if (i >= steps) break;
        if (t > maxDist) break;
        vec3 p = ro + dir * t;
        float d = atmosphericSdfField(p, ro, spacing, jitter, positionMode,
                                      fbmFrequency, fbmOctaves,
                                      windDrivenPositions, organicRotation,
                                      organicSpin, infinite, fadeStart, fadeEnd,
                                      boundRadius, scale, rot, type, params0,
                                      params1, seed, tClock);
        if (isnan(d)) break;
        if (d < eps) {
            hit = true;
            hitT = t;
            break;
        }
        t += max(d * 0.7, eps);
        if (t > maxDist) break;
    }
    if (!hit) return vec4(0.0);

    vec3 hitP = ro + dir * hitT;
    float eps2 = max(eps, spacing * 0.002);
    vec3 n = atmosphericSdfGradient(hitP, ro, eps2, spacing, jitter,
                                    positionMode, fbmFrequency, fbmOctaves,
                                    windDrivenPositions, organicRotation,
                                    organicSpin, infinite, fadeStart, fadeEnd,
                                    boundRadius, scale, rot, type, params0,
                                    params1, seed, tClock);
    if (dot(n, n) < 1.0e-8) n = -dir;

    // Shading: ambient sky + sun diffuse + Blinn-Phong spec + emission/rim.
    vec3 sun = sunDir;
    float sunLen = length(sun);
    if (!(sunLen > 1.0e-6) || isinf(sunLen)) {
        sun = vec3(0.0, 1.0, 0.0);
    } else {
        sun /= sunLen;
    }
    float day = clamp(dayFactor, 0.0, 1.0);
    if (isnan(day) || isinf(day)) day = 0.0;
    float diffuse = max(dot(n, sun), 0.0) * day;
    vec3 ambientSky = mix(vec3(0.16, 0.19, 0.25), max(skyRadiance, vec3(0.0)),
                          0.65) * (0.45 + 0.25 * clamp(n.y, 0.0, 1.0));
    vec3 halfVec = sun - dir;
    float halfLen = length(halfVec);
    vec3 h = (halfLen > 1.0e-6 && !isinf(halfLen)) ? halfVec / halfLen : sun;
    float shininess = mix(64.0, 4.0, roughness);
    float specular = pow(max(dot(n, h), 0.0), shininess) *
                     (1.0 - roughness) * 0.35 * day *
                     clamp(dot(n, sun), 0.0, 1.0);
    float rim = pow(clamp(1.0 - abs(dot(n, dir)), 0.0, 1.0), 3.0) *
                emission * 0.8;
    vec3 lit = color * (ambientSky +
                        vec3(1.0, 0.96, 0.88) * diffuse * 0.85 +
                        vec3(emission)) +
               vec3(specular) + color * rim;
    float alpha = clamp(opacity, 0.0, 1.0);
    return vec4(max(lit, vec3(0.0)), alpha);
}

#endif  // ATMOSPHERIC_SDF_GLSL
