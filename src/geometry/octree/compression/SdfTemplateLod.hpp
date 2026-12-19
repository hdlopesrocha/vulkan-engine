#pragma once

#include <cstdint>

#include "src/geometry/octree/compression/SdfRepresentationKind.hpp"

// One independently evaluable level of a geometry template. Level 0 is the
// coarsest selectable representation; higher levels restore additional detail.
struct SdfTemplateLod {
    uint32_t level = 0;
    SdfRepresentationKind kind = SdfRepresentationKind::Original;
    uint64_t memoryBytes = 0;
    float maxSdfError = 0.0f;
    float rmsSdfError = 0.0f;
    float surfaceErrorEstimate = 0.0f;
    float normalDeviationDegrees = 0.0f;
    float gpuEvalCost = 1.0f;
    uint32_t residualLayerCount = 0;
};
