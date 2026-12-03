#ifndef STARS_GLSL
#define STARS_GLSL

// Direction-space star field, shared by the on-screen sky (SkyRenderer.frag)
// and the equirectangular reflection probe (SkyRendererEquirect.frag) so a star
// sits at the SAME direction in both.
//
// Why this exists: both call sites used to hash something that was not the
// view direction.
//   * SkyRenderer.frag hashed floatBitsToUint(fragPosWorld.xy) — the far-plane
//     world position. That is per-pixel white noise pinned to the projection,
//     so rotating the camera re-rolled every pixel (shimmer) and grazing rays
//     near the horizon changed the far-plane position fastest, smearing the
//     noise into streaks.
//   * SkyRendererEquirect.frag hashed fract(sin(dot(dir.xz * 1000, ...))),
//     which drops dir.y (the pattern collapses toward the poles), is aliased to
//     hell at a 1000x frequency, and loses all precision in a sin() of large
//     arguments.
//
// The field below is a lattice in DIRECTION space: the unit sphere is
// partitioned by floor(dir * STAR_CELLS), every cell holds at most one
// candidate star at a hashed point inside it, and the disc radius is kept below
// the guaranteed centre-to-boundary distance so a star is never clipped by a
// cell edge. The result is a pure function of the view direction: invariant to
// camera position, orientation, projection and resolution, and free of poles,
// seams and screen-space structure.

// Cells per unit direction. 120 gives ~0.48 degree cells (~180k cells on the
// sphere) and, at the occupancy below, roughly 2.5k stars — a convincing
// naked-eye night sky.
const float STAR_CELLS = 120.0;
// Disc radius as a fraction of a cell. Must stay < 0.25: the centre jitter is
// +/-0.25 cell, so this guarantees the disc cannot reach a cell boundary.
const float STAR_RADIUS_FRACTION = 0.20;
// Fraction of cells that host a star.
const float STAR_OCCUPANCY = 0.014;

// Three-mix hash of an integer cell + salt -> [0,1). Reuses the engine's PCG
// helper (noise/Perlin.glsl) instead of a sin() hash: bit-mixing only, exact
// at any coordinate magnitude, no vendor-specific behaviour.
float starHash(ivec3 c, int salt) {
    uvec3 u = uvec3(c) + uvec3(uint(salt) * 0x9E3779B9u);
    uint h = pcgHash(u.x);
    h = pcgHash(h ^ u.y);
    h = pcgHash(h ^ u.z);
    return uintToUnitFloat(h);
}

// Star radiance along `dir` (0 where there is no star), scaled by `mask`
// (night factor * authored intensity).
vec3 starField(vec3 dir, float mask) {
    if (mask <= 0.001) return vec3(0.0);
    ivec3 cell = ivec3(floor(dir * STAR_CELLS));
    // Occupancy test first: ~98.6% of pixels stop after one hash.
    if (starHash(cell, 1) > STAR_OCCUPANCY) return vec3(0.0);
    // Star centre: the cell's midpoint plus a bounded jitter, projected back to
    // the unit sphere. Cells this far from the origin are never degenerate
    // (|dir| == 1 implies |cell| is O(STAR_CELLS)).
    vec3 j = vec3(starHash(cell, 2), starHash(cell, 3), starHash(cell, 4));
    vec3 centre = normalize(vec3(cell) + 0.5 + (j - 0.5) * 0.5);
    // Chord length between unit vectors ~= angular distance in radians.
    float d = length(dir - centre);
    float r = STAR_RADIUS_FRACTION / STAR_CELLS;
    float disc = 1.0 - smoothstep(r * 0.25, r, d);
    if (disc <= 0.0) return vec3(0.0);
    // Magnitude distribution: many faint stars, a few bright ones (b^2 biases
    // toward the faint end).
    float b = starHash(cell, 5);
    float bright = 0.20 + 0.80 * b * b;
    // Subtle colour temperature spread (blue-white .. warm-white).
    vec3 tint = mix(vec3(0.78, 0.84, 1.00), vec3(1.00, 0.93, 0.82),
                    starHash(cell, 6));
    return tint * (disc * bright * mask);
}

#endif // STARS_GLSL
