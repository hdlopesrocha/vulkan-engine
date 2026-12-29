#ifndef BOTANICAL_BARK_GLSL
#define BOTANICAL_BARK_GLSL

// Species-aware procedural bark construction for the existing 3D procedural
// material evaluator. The base bark profile files still provide the recipe
// tuple and Lipschitz-bounded lattice; this filter reshapes the structural
// field (plates/fissures/peeling/twist) and shading responses by species model
// selected from the stable existing material base:
//   27 Bark_004 -> Olea europaea (twisted ridges, knots)
//   28 Bark_005 -> Arbutus unedo (irregular peeling flakes)
//   29 Bark_006 -> Quercus ilex (dense fine/medium fissures)
//   30 Bark_006_Grey -> Quercus suber (thick cork plates, exposed cork gaps)
//   31 Bark_Pine_003 -> Pinus pinaster (layered plates, longitudinal cracks)
//   33 Bark_Pine_002 -> Pinus pinea (age-dependent mosaic plates)
//
// Uses only existing periodic wave/cell primitives so geometry stays inside the
// declared bark bounds; large fissures belong to the SDF field while fine
// roughness/detail stays in shading and existing multi-scale displacement.

float botanicalBarkEdgeFissure(vec3 q, vec3 counts, float width, float seed) {
    Proc3Cell c = proc3Cell(q, counts, 0, seed);
    return 1.0 - smoothstep(0.0, max(width, 0.001), c.edge);
}

void botanicalBarkSpecies(const ProceduralTextureParamsGpu p, vec3 q,
                          vec3 wq, float seed, inout Proc3Fields f) {
    const uint base = p.header.x;
    if (base != 27u && base != 28u && base != 29u && base != 30u &&
        base != 31u && base != 33u) {
        return;
    }
    const float rows = max(1.0, floor(p.shapeA.x + 0.5));
    const float depth = clamp(p.shapeA.w, 0.0, 1.5);
    const float macro = proc3Wave1(q, max(2.0, floor(p.extraA.x + 0.5)),
                                   seed + 311.0);
    float fissure = 0.0;
    float plate = macro * 0.5 + 0.5;
    float exposed = 0.0;
    float twist = 0.0;

    if (base == 30u) { // Quercus suber: thick cork plates + clean fissures
        vec3 corkQ = vec3(wq.x, wq.y * 0.55, wq.z);
        Proc3Cell c = proc3Cell(corkQ, vec3(max(2.0, floor(rows * 0.75)),
                                           max(2.0, floor(rows * 0.30)),
                                           max(2.0, floor(rows * 0.75))),
                                0, seed + 401.0);
        float crack = 1.0 - smoothstep(0.0, 0.055 + 0.075 * depth, c.edge);
        float pore = proc3Wave(corkQ, vec3(7.0, 3.0, 7.0), seed + 403.0);
        float removed = smoothstep(0.58, 0.82,
            proc3Wave(wq, vec3(3.0, 1.0, 3.0), seed + 409.0) * 0.5 + 0.5);
        float corkSurface = 0.16 + 0.12 * pore - 0.22 * crack;
        f.sdSolid = mix(f.sdSolid, corkSurface, 0.55) - removed * 0.14;
        fissure = crack;
        exposed = removed;
        plate = 1.0 - crack;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.35 + 0.5 * plate + 0.2 * pore, 0.0, 1.0);
        f.jointMask = clamp(max(crack * 0.95, removed * 0.6), 0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * sin((wq.y * rows + pore) * 12.566),
                         0.0, 1.0);
        f.motif = clamp(removed + crack * 0.35, 0.0, 1.0);
        f.bump = clamp(0.18 * pore * pore + 0.20 * (1.0 - crack), 0.0, 1.0);
        f.accentBias += 0.08 * (1.0 - removed);
#endif
    } else if (base == 29u) { // Quercus ilex: dense fine/medium fissures
        float fine = botanicalBarkEdgeFissure(
            wq, vec3(max(3.0, floor(rows * 1.4)), max(2.0, floor(rows * 0.75)),
                     max(3.0, floor(rows * 1.4))), 0.045 + 0.05 * depth,
            seed + 421.0);
        float ridge = proc3Wave(wq, vec3(9.0, 4.0, 9.0), seed + 423.0);
        f.sdSolid += 0.10 * ridge - 0.10 * fine;
        fissure = fine;
        plate = 1.0 - fine;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.30 + 0.55 * plate + 0.15 * ridge, 0.0, 1.0);
        f.jointMask = clamp(fine * 0.8 + 0.15 * (0.5 - 0.5 * ridge), 0.0, 1.0);
        f.bump = clamp(0.12 * ridge * ridge + 0.16 * fine, 0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * proc3Wave1(wq, max(2.0, rows * 2.0),
                                                seed + 425.0), 0.0, 1.0);
#endif
    } else if (base == 27u) { // Olea europaea: twisted folds + knots/scars
        float angle = 0.55 * q.y + 0.15 * macro;
        float ca = cos(angle);
        float sa = sin(angle);
        vec3 twisted = vec3(q.x * ca - q.z * sa, q.y,
                            q.x * sa + q.z * ca);
        float ridge = proc3Wave(twisted, vec3(max(2.0, floor(rows * 0.8)),
                                              max(2.0, floor(rows * 0.35)),
                                              max(2.0, floor(rows * 0.8))),
                                seed + 431.0);
        float crack = botanicalBarkEdgeFissure(
            twisted, vec3(max(2.0, floor(rows * 0.9)),
                          max(2.0, floor(rows * 0.45)),
                          max(2.0, floor(rows * 0.9))), 0.07, seed + 433.0);
        Proc3Cell knotCell = proc3Cell(q, vec3(max(2.0, floor(rows * 0.5)),
                                               max(2.0, floor(rows * 0.35)),
                                               max(2.0, floor(rows * 0.5))),
                                        0, seed + 437.0);
        float knot = smoothstep(0.80, 0.97, knotCell.hash2) *
                     (1.0 - smoothstep(0.06, 0.22, length(knotCell.local.xz)));
        f.sdSolid += 0.20 * ridge - 0.14 * crack - 0.18 * knot;
        twist = ridge;
        fissure = clamp(crack + knot * 0.6, 0.0, 1.0);
        plate = 0.5 + 0.5 * ridge;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.25 + 0.5 * (0.5 + 0.5 * ridge) +
                               0.2 * crack, 0.0, 1.0);
        f.jointMask = clamp(crack * 0.85 + knot * 0.8, 0.0, 1.0);
        f.motif = clamp(knot, 0.0, 1.0);
        f.bump = clamp(0.15 * abs(ridge) + 0.16 * knot, 0.0, 1.0);
#endif
    } else if (base == 31u) { // Pinus pinaster: layered longitudinal plates
        float vertical = botanicalBarkEdgeFissure(
            vec3(wq.x, wq.y * 0.45, wq.z),
            vec3(max(2.0, floor(rows * 0.9)), max(2.0, floor(rows * 0.35)),
                 max(2.0, floor(rows * 0.9))), 0.06 + 0.04 * depth,
            seed + 441.0);
        float horizontal = pow(max(0.0, sin(6.2831853 *
            (q.y * max(1.0, floor(rows * 0.45)) +
             proc3Wave1(wq, max(2.0, rows * 0.35), seed + 443.0)))), 8.0);
        float flake = proc3Wave(wq, vec3(max(2.0, floor(rows * 1.1)),
                                         max(2.0, floor(rows * 2.2)),
                                         max(2.0, floor(rows * 1.1))),
                                seed + 445.0);
        float plateMask = clamp(1.0 - vertical - horizontal * 0.8, 0.0, 1.0);
        f.sdSolid += 0.14 * plateMask * flake - 0.16 * vertical -
                     0.10 * horizontal;
        fissure = clamp(vertical + horizontal * 0.75, 0.0, 1.0);
        plate = plateMask;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.22 + 0.58 * plateMask +
                               0.18 * horizontal, 0.0, 1.0);
        f.jointMask = clamp(vertical * 0.9 + horizontal * 0.65, 0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * flake, 0.0, 1.0);
        f.bump = clamp(0.22 * plateMask * abs(flake) + 0.18 * fissure,
                       0.0, 1.0);
#endif
    } else if (base == 33u) { // Pinus pinea: age-dependent mosaic plates
        float age = clamp(p.shapeD.w * 0.5 + 0.5, 0.0, 1.0);
        float plateFreq = mix(1.9, 1.15, age);
        vec3 pq = vec3(wq.x * plateFreq, wq.y * 0.55, wq.z * plateFreq);
        float crack = botanicalBarkEdgeFissure(
            pq, vec3(max(2.0, floor(rows * plateFreq)),
                     max(2.0, floor(rows * 0.32)),
                     max(2.0, floor(rows * plateFreq))),
            0.06 + 0.07 * depth, seed + 451.0);
        float plateBump = proc3Wave(pq, vec3(max(2.0, floor(rows * 0.55)),
                                             max(2.0, floor(rows * 0.25)),
                                             max(2.0, floor(rows * 0.55))),
                                    seed + 453.0);
        f.sdSolid += 0.16 * plateBump * (1.0 - crack) - 0.20 * crack;
        fissure = crack;
        plate = 1.0 - crack;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.28 + (0.35 + 0.35 * age) * plate +
                               0.15 * plateBump, 0.0, 1.0);
        f.jointMask = clamp(crack * 0.95, 0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * plateBump, 0.0, 1.0);
        f.motif = clamp(plate * age, 0.0, 1.0);
        f.bump = clamp(0.18 * abs(plateBump) + 0.20 * crack, 0.0, 1.0);
        f.accentBias += 0.06 * plate * age;
#endif
    } else if (base == 28u) { // Arbutus unedo: peeling flakes + exposed bark
        float peelWave = proc3Wave(wq, vec3(max(2.0, floor(rows * 0.7)),
                                            max(2.0, floor(rows * 0.42)),
                                            max(2.0, floor(rows * 0.7))),
                                  seed + 461.0) * 0.5 + 0.5;
        float peelEdge = botanicalBarkEdgeFissure(
            wq, vec3(max(2.0, floor(rows * 0.8)),
                     max(2.0, floor(rows * 0.55)),
                     max(2.0, floor(rows * 0.8))), 0.08, seed + 463.0);
        float peel = smoothstep(0.46, 0.72, peelWave);
        float under = smoothstep(0.62, 0.88, 1.0 - peelWave);
        float lift = peelWave * (1.0 - peel) + 0.18 * peelEdge;
        f.sdSolid += 0.15 * lift - 0.20 * under - 0.08 * peel;
        exposed = clamp(under + peel * 0.35, 0.0, 1.0);
        fissure = clamp(peelEdge * 0.4 + under, 0.0, 1.0);
        plate = peel;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.18 + 0.72 * under + 0.2 * peel, 0.0, 1.0);
        f.jointMask = clamp(exposed * 0.8 + peelEdge * 0.5, 0.0, 1.0);
        f.motif = clamp(peel, 0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * sin((wq.y * rows + peelWave) * 8.0),
                         0.0, 1.0);
        f.bump = clamp(0.16 * lift + 0.12 * peelEdge, 0.0, 1.0);
#endif
    }

#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    if (base != 28u) {
        f.materialStyle = vec4(
            clamp(0.08 + 0.12 * exposed, 0.0, 1.0),
            clamp(0.25 + 0.35 * fissure, 0.0, 1.0),
            0.0,
            clamp(0.7 + 0.35 * plate - 0.25 * fissure, 0.0, 1.0));
    } else {
        f.materialStyle = vec4(0.14, 0.30 + 0.30 * fissure, 0.0,
                               clamp(0.85 + 0.35 * plate, 0.0, 1.0));
    }
#endif
}

#endif // BOTANICAL_BARK_GLSL
