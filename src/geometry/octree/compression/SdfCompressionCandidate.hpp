#pragma once

#include <cstdint>

#include "src/geometry/octree/compression/SdfErrorBounds.hpp"
#include "src/geometry/octree/compression/SdfRepresentationKind.hpp"

// One fully evaluated representation candidate produced for a region. The
// optimizer only sees costs and measured errors, keeping it independent from
// the individual compression algorithms.
struct SdfCompressionCandidate {
    SdfRepresentationKind kind = SdfRepresentationKind::Original;
    bool valid = true;
    bool requiresNewTemplate = true;
    uint32_t existingTemplateId = 0;
    uint64_t totalBytes = 0;
    uint64_t templateBytes = 0;
    uint64_t instanceBytes = 0;
    uint64_t coefficientBytes = 0;
    uint64_t residualBytes = 0;
    float gpuEvalCost = 1.0f;
    float memoryAccessCost = 1.0f;
    float cpuCostMs = 0.0f;
    SdfErrorBounds errorBounds;
};
