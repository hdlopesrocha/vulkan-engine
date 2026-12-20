#ifndef OCTREE_RAYMARCH_REFINE_GLSL
#define OCTREE_RAYMARCH_REFINE_GLSL

// Field-sample refinement operation (hit-band secant + crossing bracket).
#include "RaymarchPrelude.glsl"
#include "RaymarchField.glsl"

// Safeguarded root refinement for a sign-change bracket [t0,t1] of the
// displaced field. The first two iterations bisect (guaranteed bracket
// reduction); later iterations try a secant step clamped to the bracket and
// fall back to bisection when the secant leaves it. The loop stops on the
// residual or interval-width tolerance, so a hard iteration cap never
// determines ordinary precision.
// Unified field-sample refinement for both the hit-band secant and the
// crossing bracket. One static rmField() call site covers both algorithms
// (mode 0 = hit band, mode 1 = crossing); the previous separate functions
// duplicated the complete procedural field evaluator after inlining.
float rmRefineField(int mode, uint node, vec3 ro, vec3 rd, int material,
                    bool waterRoot, float a0, float fa0, float a1, float fa1,
                    float eps, out float residual, out int iters) {
    residual = abs(fa1);
    iters = 0;

    // Mode 0: secant refinement of a tolerance-band hit, clamped to the band.
    float hitT0 = a0, hitF0 = fa0, hitT1 = a1, hitF1 = fa1;
    int hitIter = 0;
    const float hitBaseT = a1;
    if (mode == 0) {
        if (!(hitT0 < hitT1) || !(abs(hitT1 - hitT0) > 1.0e-8) ||
            abs(hitF0) <= eps)
            return hitT1;
    }

    // Mode 1: safeguarded bisection/secant refinement of a sign change.
    float lo = a0, flo = fa0, hi = a1, fhi = fa1;
    float fieldEps = max(eps * 0.05, 1.0e-6);
    int step = 0;
    bool finalSample = false;

    while (true) {
        float sampleT;
        bool sampleIsHit = false;
        bool sampleIsFinal = false;
        bool countSample = false;

        if (mode == 0) {
            if (hitIter >= 2 || abs(hitF1 - hitF0) < 1.0e-12)
                return clamp(hitT1, hitBaseT - eps, hitBaseT + eps);
            float den0 = hitF1 - hitF0;
            sampleT = clamp(hitT1 - hitF1 * (hitT1 - hitT0) / den0,
                            min(hitT0, hitT1), max(hitT0, hitT1));
            sampleT = clamp(sampleT, hitBaseT - eps, hitBaseT + eps);
            sampleIsHit = true;
            countSample = true;
        } else {
            bool done = finalSample || step >= RM_REFINE_STEPS;
            if (done) {
                sampleT = 0.5 * (lo + hi);
                sampleIsFinal = true;
            } else if (hi - lo <= fieldEps) {
                finalSample = true;
                continue;
            } else {
                float den1 = fhi - flo;
                if (step >= 2 && abs(den1) > 1.0e-12) {
                    sampleT = hi - fhi * (hi - lo) / den1;
                    if (!(sampleT > lo && sampleT < hi))
                        sampleT = 0.5 * (lo + hi);
                } else {
                    sampleT = 0.5 * (lo + hi);
                }
                countSample = true;
            }
        }

        if (countSample) rmCount(RM_COUNTER_BISECT_EVALS);
        float bBase, bMax;
        float fm = rmField(node, ro + rd * sampleT, material, waterRoot,
                           bBase, bMax);
        if (sampleIsHit) {
            if (isnan(fm))
                return clamp(hitT1, hitBaseT - eps, hitBaseT + eps);
            hitT0 = hitT1;
            hitF0 = hitF1;
            hitT1 = sampleT;
            hitF1 = fm;
            ++hitIter;
            if (abs(hitF1) < 1.0e-6)
                return clamp(hitT1, hitBaseT - eps, hitBaseT + eps);
        } else {
            if (sampleIsFinal) {
                if (!isnan(fm)) residual = abs(fm);
                return sampleT;
            }
            ++iters;
            if (isnan(fm)) {
                finalSample = true;
                continue;
            }
            if (fm > 0.0) { lo = sampleT; flo = fm; }
            else { hi = sampleT; fhi = fm; }
            residual = abs(fm);
            ++step;
            if (residual <= fieldEps) finalSample = true;
        }
    }
}

float rmRefineCrossing(uint node, vec3 ro, vec3 rd, int material, bool waterRoot,
                       float t0, float f0, float t1, float f1, float eps,
                       out float residual, out int iters) {
    return rmRefineField(1, node, ro, rd, material, waterRoot,
                         t0, f0, t1, f1, eps, residual, iters);
}

#endif // RAYMARCHREFINE_GLSL
