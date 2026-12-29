#pragma once

#include <cstdint>

// Optional diagnostics from applying the coarticulation model to a plan.
struct CoarticulationDiagnostics {
    uint32_t segmentsVisited = 0;
    uint32_t transitionsApplied = 0;
    uint32_t vowelTransitions = 0;
    uint32_t consonantTransitions = 0;
    uint32_t boundariesSkipped = 0;
    uint32_t diphthongTransitions = 0;
    uint32_t nasalTransitions = 0;
    float maxFormantShiftHz = 0.0f;
    float meanAbsFormantShiftHz = 0.0f;
};
