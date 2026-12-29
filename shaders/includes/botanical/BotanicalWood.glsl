#ifndef BOTANICAL_WOOD_GLSL
#define BOTANICAL_WOOD_GLSL

// Species-aware wood grain, growth rings, knots and decay for exposed/broken
// wood. Applied on top of the existing wood material recipe (base 32,
// Wood_015, the exposed-grey wood profile used by tree exports) and reusable
// by bark exposed-wood paths. All structure is periodic 3D wave/cell math.

float botanicalWoodRing(vec3 q, float frequency, float seed) {
    float warp = proc3Wave(q, vec3(max(2.0, floor(frequency * 0.25)),
                                   2.0, max(2.0, floor(frequency * 0.25))),
                           seed + 503.0);
    return 0.5 + 0.5 * sin((q.x + q.z) * frequency * 6.2831853 +
                           warp * 1.7);
}

void botanicalWoodSpecies(const ProceduralTextureParamsGpu p, vec3 q,
                          vec3 wq, float seed, inout Proc3Fields f) {
    const uint base = p.header.x;
    if (base != 32u && base != 38u) return;
    const float rows = max(1.0, floor(p.shapeA.x + 0.5));
    const float fiber = proc3Wave(q, vec3(max(2.0, floor(rows * 0.6)),
                                          max(2.0, floor(rows * 1.6)),
                                          max(2.0, floor(rows * 0.6))),
                                  seed + 511.0);
    const float ring = botanicalWoodRing(q, max(2.0, floor(rows * 0.35)),
                                         seed + 513.0);
    const float knotCell = proc3Cell(
        q, vec3(max(2.0, floor(rows * 0.5)), max(2.0, floor(rows * 0.35)),
                max(2.0, floor(rows * 0.5))), 0, seed + 517.0).hash2;
    const float knot = smoothstep(0.78, 0.97, knotCell) * (1.0 - ring) *
                       (0.5 + 0.5 * abs(fiber));
    const float decayWave = proc3Wave(wq, vec3(max(2.0, floor(rows * 0.8)),
                                               max(2.0, floor(rows * 0.5)),
                                               max(2.0, floor(rows * 0.8))),
                                      seed + 521.0) * 0.5 + 0.5;
    const float decay = smoothstep(0.62, 0.9, decayWave);

    f.sdSolid += 0.07 * (ring - 0.5) + 0.06 * fiber - 0.10 * knot -
                 0.08 * decay;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    f.secondaryMix = clamp(0.25 + 0.45 * ring + 0.2 * fiber, 0.0, 1.0);
    f.strata = clamp(ring, 0.0, 1.0);
    f.motif = clamp(knot + decay * 0.5, 0.0, 1.0);
    f.jointMask = clamp(decay * 0.5, 0.0, 1.0);
    f.bump = clamp(0.16 * abs(ring - 0.5) + 0.12 * abs(fiber) +
                   0.2 * knot + 0.15 * decay, 0.0, 1.0);
    f.materialStyle = vec4(0.10 + 0.1 * decay, 0.25 + 0.3 * knot, 0.0,
                           clamp(0.75 + 0.35 * ring - 0.3 * decay, 0.0, 1.0));
#endif
}

#endif // BOTANICAL_WOOD_GLSL
