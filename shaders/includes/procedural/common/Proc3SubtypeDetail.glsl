#ifndef PROC3_SUBTYPE_DETAIL_GLSL
#define PROC3_SUBTYPE_DETAIL_GLSL

// Subtype-aware structural detail height (normalized) used by the true-SDF
// multi-scale displacement of every procedural profile. Each family/subtype
// selects anisotropic integer-periodic 3D wave vectors so strata, ripples,
// bark ridges, wood grain, masonry/mortar, cracks, aggregate, veins, pores and
// corrosion pits read as distinct geometry rather than colour-only variants.
// All terms are analytic periodic waves: bounded Lipschitz gradient (see
// proc3SubtypeDetailLipschitzQ) and no hash/cell discontinuity.

void proc3SubtypeFeatureParams(const ProceduralTextureParamsGpu p,
                               out vec3 freqA, out vec3 freqB, out vec3 freqC,
                               out vec3 weights) {
    const int fam = int(p.header.y + 0.5);
    const int sub = int(p.header.z + 0.5);
    const float rows = max(1.0, floor(p.shapeA.x + 0.5));
    const float macroF = max(2.0, floor(p.extraA.x * 1.5 + 0.5));
    const float detailF = max(2.0, floor(p.shapeB.x + 0.5));
    const float grainF = max(2.0, floor(p.shapeC.x * 0.5 + 0.5));
    const float strataF = max(2.0, floor(p.shapeD.x + 0.5));
    const float fiberF = max(2.0, floor(p.extraA.y * 0.5 + 0.5));
    const float micro = clamp(p.surfaceB.y, 0.0, 1.0);
    const float por = clamp(p.shapeC.y, 0.0, 1.0);
    const float crack = clamp(p.shapeC.z, 0.0, 1.0);
    const float erosion = clamp(p.shapeB.z, 0.0, 1.0);
    const float rowF = max(2.0, floor(rows + 0.5));

    freqA = vec3(macroF, detailF, macroF);
    freqB = vec3(detailF, detailF, detailF);
    freqC = vec3(grainF, detailF, grainF);
    weights = vec3(0.28, 0.18, 0.10);

    if (fam == 0) { // Ground / soil / ice / roots
        freqA = vec3(macroF, detailF, macroF);
        freqB = vec3(detailF, max(2.0, floor(detailF * 0.6 + 0.5)), detailF);
        freqC = vec3(grainF, detailF, grainF);
        weights = vec3(0.26 + 0.22 * por, 0.18 + 0.18 * micro,
                       0.08 + 0.12 * crack);
        if (sub == 8) { weights.x *= 0.60; weights.z *= 0.55; }
        else if (sub == 9) { weights.x *= 1.25; weights.y *= 1.15; }
        else if (sub == 10) {
            freqA = vec3(detailF, 2.0, max(2.0, floor(detailF * 0.5 + 0.5)));
            weights.x *= 1.25;
        } else if (sub == 11) { weights.y *= 1.55; weights.x *= 0.85; }
        else if (sub == 12) {
            freqA = vec3(detailF, 2.0, max(2.0, floor(detailF * 0.6 + 0.5)));
            weights.x = 0.30; weights.z = 0.22;
        } else if (sub == 13) {
            freqA = vec3(2.0, fiberF, 2.0);
            freqC = vec3(fiberF, 2.0, fiberF);
            weights = vec3(0.26, 0.16, 0.22);
        } else if (sub == 14 || sub == 15) {
            freqA = vec3(detailF, 2.0, detailF);
            freqC = vec3(detailF, max(2.0, floor(detailF * 0.5 + 0.5)),
                         detailF);
            weights = vec3(0.16, sub == 15 ? 0.20 : 0.10, 0.28);
        }
    } else if (fam == 1) { // Grass
        freqA = vec3(detailF, macroF, detailF);
        freqB = vec3(fiberF, 2.0, fiberF);
        freqC = vec3(grainF, detailF, grainF);
        weights = vec3(0.22, 0.34, 0.16);
        if (sub == 5) { weights.x *= 1.1; weights.y *= 0.95; }
        else if (sub == 6) {
            freqC = vec3(2.0, fiberF, 2.0);
            weights.z = 0.24;
        }
    } else if (fam == 2) { // Rock: strata, chunks, fractures/veins
        freqA = vec3(macroF, strataF, macroF);
        freqB = vec3(detailF, max(2.0, floor(detailF * 0.7 + 0.5)), detailF);
        freqC = vec3(detailF, 2.0, detailF);
        weights = vec3(0.26, 0.22, 0.10 + 0.16 * crack);
        if (sub == 10) { // marble veins
            freqC = vec3(detailF, max(2.0, floor(detailF * 0.4 + 0.5)),
                         detailF);
            weights = vec3(0.12, 0.14, 0.24);
        } else if (sub == 11) { weights.y *= 1.18; weights.z *= 1.15; }
        else if (sub == 12) { weights.x *= 0.70; weights.y *= 0.85; }
        else if (sub == 13) { weights.z = 0.28; }
        else if (sub == 14) {
            freqB = vec3(detailF, detailF, detailF);
            weights.y = 0.32;
        } else if (sub == 15) {
            freqB = vec3(grainF, detailF, grainF);
            weights.y = 0.28; weights.z = 0.16;
        }
    } else if (fam == 3) { // Sand: ripples + grain
        freqA = vec3(detailF, 2.0, max(2.0, floor(detailF * 0.5 + 0.5)));
        freqB = vec3(grainF, detailF, grainF);
        freqC = vec3(macroF, 2.0, macroF);
        weights = vec3(0.30, 0.14 * (0.5 + 0.5 * micro), 0.10);
        if (sub == 5) { weights.x *= 1.20; }
        else if (sub == 6) { weights.y *= 1.55; weights.x *= 0.85; }
        else if (sub == 7) { weights.x *= 0.70; weights.y *= 1.20; }
        else if (sub == 8) { weights.x *= 1.15; weights.z *= 1.2; }
    } else if (fam == 4) { // Mud: plates, grain and desiccation cracks
        freqA = vec3(detailF, 2.0, detailF);
        freqB = vec3(grainF, detailF, grainF);
        freqC = vec3(detailF, max(2.0, floor(detailF * 0.6 + 0.5)),
                     detailF);
        weights = vec3(0.20, 0.16, 0.08 + 0.22 * crack);
        if (sub == 5) { weights.x *= 0.55; weights.z *= 0.45; }
        else if (sub == 6) { weights.x *= 1.20; weights.y *= 1.10; }
        else if (sub == 7) { weights.z = 0.30; }
        else if (sub == 8) {
            freqB = vec3(fiberF, detailF, fiberF);
            weights.y = 0.22; weights.z = 0.18;
        }
    } else if (fam == 5) { // Gravel / sediment
        freqA = vec3(macroF, detailF, macroF);
        freqB = vec3(detailF, detailF, detailF);
        freqC = vec3(grainF, 2.0, grainF);
        weights = vec3(0.26, 0.22, 0.14);
        if (sub == 5) { weights.x *= 0.85; weights.y *= 1.05; }
        else if (sub == 6) { weights.x *= 0.80; weights.z *= 1.25; }
        else if (sub == 7) { weights.x *= 1.10; weights.y *= 1.10; }
    } else if (fam == 6) { // Masonry / concrete / mortar
        freqA = vec3(detailF, macroF, detailF);
        freqB = vec3(grainF, detailF, grainF);
        freqC = vec3(detailF, 2.0, detailF);
        weights = vec3(0.18, 0.14, 0.10 + 0.14 * erosion);
        if (sub == 11) { // rough concrete aggregate
            freqA = vec3(macroF, detailF, macroF);
            freqB = vec3(grainF * 1.5, detailF, grainF * 1.5);
            weights = vec3(0.16, 0.24, 0.10);
        } else if (sub == 12) { // cracked concrete
            freqC = vec3(detailF, 2.0, detailF);
            weights = vec3(0.12, 0.16, 0.26);
        } else if (sub == 13) { // mortar
            freqB = vec3(grainF * 1.6, detailF, grainF * 1.6);
            weights = vec3(0.10, 0.24, 0.10);
        } else if (sub == 14) { weights.x *= 1.15; weights.y *= 1.15; }
        else if (sub == 15) { weights.x *= 1.25; weights.y *= 1.25; weights.z *= 1.15; }
    } else if (fam == 7) { // Tile / ceramic
        freqA = vec3(detailF, macroF, detailF);
        freqB = vec3(grainF, detailF, grainF);
        freqC = vec3(detailF, 2.0, detailF);
        weights = vec3(0.12, 0.10, 0.10 + 0.12 * erosion);
        if (sub == 13) { weights = vec3(0.08, 0.06, 0.06); }
        else if (sub == 14) { weights.x *= 1.10; weights.y *= 1.15; weights.z *= 1.35; }
    } else if (fam == 8) { // Wood / roots
        freqA = vec3(fiberF, 2.0, fiberF);
        freqB = vec3(macroF, detailF, macroF);
        freqC = vec3(grainF, 2.0, grainF);
        weights = vec3(0.28, 0.14, 0.12);
        if (sub == 9) { weights.x *= 0.55; }
        else if (sub == 10) { weights.z = 0.24; }
        else if (sub == 11) { weights.z = 0.22; weights.y = 0.18; }
        else if (sub == 12) {
            freqA = vec3(detailF, fiberF, detailF);
            freqC = vec3(2.0, fiberF, 2.0);
            weights = vec3(0.26, 0.14, 0.22);
        }
    } else if (fam == 9) { // Bark ridges, furrows and growth
        freqA = vec3(macroF, 2.0, macroF);
        freqB = vec3(detailF, detailF, detailF);
        freqC = vec3(grainF, 2.0, grainF);
        weights = vec3(0.32 + 0.12 * clamp(p.shapeA.w, 0.0, 1.5),
                       0.18, 0.10 + 0.12 * crack);
        if (sub == 7) { weights.z = 0.24; }
        else if (sub == 8) { weights.y = 0.22; weights.z = 0.16; }
        else if (sub == 9) { freqA = vec3(macroF, 3.0, macroF); weights.x *= 1.15; }
    } else if (fam == 10) { // Metal / painted / corroded / worn
        freqA = vec3(detailF, 2.0, grainF);
        freqB = vec3(macroF, detailF, macroF);
        freqC = vec3(grainF, detailF, grainF);
        weights = vec3(0.10, 0.12, 0.08 + 0.14 * por);
        if (sub == 9 || sub == 12) {
            freqC = vec3(grainF, detailF, grainF);
            weights = vec3(0.06, 0.10, 0.26);
        } else if (sub == 11) {
            weights.x *= 0.70; weights.y = 0.10; weights.z = 0.18;
        } else if (sub == 13) {
            weights.x *= 1.30; weights.z *= 0.80; weights.y *= 1.10;
        }
    } else if (fam == 11) { // Coating / concrete / paint
        freqA = vec3(macroF, detailF, macroF);
        freqB = vec3(grainF, detailF, grainF);
        freqC = vec3(detailF, 2.0, detailF);
        weights = vec3(0.18, 0.16, 0.07 + 0.20 * crack);
        if (sub == 1) { weights.y *= 1.25; }
        else if (sub == 2 || sub == 10) { weights.z = 0.26; weights.x *= 0.8; }
        else if (sub == 6 || sub == 12) { weights.x *= 1.15; weights.y *= 1.05; }
        else if (sub == 8 || sub == 9) { weights.y *= 1.25; }
        else if (sub == 11) { weights.y = 0.24; weights.x *= 0.7; }
    } else { // Organic / crystal / lava / marble
        freqA = vec3(detailF, detailF, detailF);
        freqB = vec3(macroF, detailF, macroF);
        freqC = vec3(detailF, 2.0, detailF);
        weights = vec3(0.22, 0.18, 0.12);
        if (sub == 4) { weights.z = 0.24; }
        else if (sub == 5 || sub == 6) { weights.x = 0.28; weights.z = 0.14; }
        else if (sub == 7) { weights.x *= 0.50; weights.z = 0.24; }
        else if (sub == 8) { weights.z = 0.18; }
        else if (sub == 9) { weights.x = 0.26; }
    }
    // Keep per-frequency multipliers inside a bounded safe range so geometry
    // never leaves the declared periodic lattice.
    const float hi = 64.0;
    freqA = clamp(floor(freqA + 0.5), vec3(2.0), vec3(hi));
    freqB = clamp(floor(freqB + 0.5), vec3(2.0), vec3(hi));
    freqC = clamp(floor(freqC + 0.5), vec3(2.0), vec3(hi));
    weights = clamp(weights, vec3(0.0), vec3(0.60));
}

float proc3SubtypeDetailHeight(const ProceduralTextureParamsGpu p, vec3 q,
                               float seed) {
    vec3 fA, fB, fC, w;
    proc3SubtypeFeatureParams(p, fA, fB, fC, w);
    const float s = float(p.header.w % 100000u) + seed;
    float h = w.x * proc3Wave(q, fA, s + 201.0);
    h += w.y * proc3Wave(q, fB, s + 203.0);
    h += w.z * (0.5 - abs(proc3Wave(q, fC, s + 205.0)));
    return clamp(h, -1.0, 1.0);
}

float proc3SubtypeDetailLipschitzQ(const ProceduralTextureParamsGpu p) {
    vec3 fA, fB, fC, w;
    proc3SubtypeFeatureParams(p, fA, fB, fC, w);
    return w.x * procLipWave3(fA) + w.y * procLipWave3(fB) +
           w.z * procLipWave3(fC);
}

#endif // PROC3_SUBTYPE_DETAIL_GLSL
