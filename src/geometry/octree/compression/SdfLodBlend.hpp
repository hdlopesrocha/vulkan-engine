#pragma once

#include <cstdint>

// Continuous LOD transition descriptor: geometry levels N (coarse) and N+1
// (fine) are smoothly mixed by coarseWeight in [0,1] instead of hard-switching.
struct SdfLodBlend {
    int coarseLevel = -1;
    int fineLevel = -1;
    float coarseWeight = 0.0f;
    bool blended() const {
        return coarseLevel >= 0 && fineLevel >= 0 &&
               coarseLevel != fineLevel &&
               coarseWeight > 1.0e-5f && coarseWeight < 1.0f - 1.0e-5f;
    }
};
