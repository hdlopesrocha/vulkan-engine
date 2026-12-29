#pragma once

#include <cstdint>

// Optional summary diagnostics from applying the vocal-tract model to a plan.
struct VocalTractDiagnostics {
    uint32_t segmentsVisited = 0;
    uint32_t vowelSegments = 0;
    uint32_t consonantSegments = 0;
    uint32_t diphthongs = 0;
    uint32_t nasalSegments = 0;
    uint32_t noiseShapedSegments = 0;
    float maxFormantShiftHz = 0.0f;
    float meanAbsFormantShiftHz = 0.0f;
    float maxNoiseCenterShiftHz = 0.0f;
};
