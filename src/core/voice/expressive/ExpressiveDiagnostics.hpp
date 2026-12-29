#pragma once

#include <cstdint>

#include "src/core/voice/expressive/ExpressiveCues.hpp"
#include "src/core/voice/expressive/ExpressiveParams.hpp"

// Diagnostics snapshot for expressive resolution and plan modulation. Values
// describe applied parameter targets/counts, not perceptual emotion accuracy.
struct ExpressiveDiagnostics {
    ExpressiveParams resolved;
    ExpressiveCues cues;
    bool explicitSelection = false;
    bool cuesApplied = false;
    uint32_t segmentsVisited = 0;
    uint32_t segmentsModulated = 0;
    uint32_t vowelsModulated = 0;
    uint32_t articulationAdjustedSegments = 0;
    float minExpressiveWeight = 1.0f;
    float maxExpressiveWeight = 1.0f;
    float maxFormantShiftHz = 0.0f;
    float maxPitchOffsetSemitones = 0.0f;
    bool identityParametersUnchanged = true;
};
