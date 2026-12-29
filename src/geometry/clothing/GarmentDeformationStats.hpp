#pragma once

#include <cstdint>

// Deterministic update counters and measured timing for one GarmentDeformer.
struct GarmentDeformationStats {
    bool valid = false;
    uint64_t updateCount = 0;
    uint64_t skippedUnchangedUpdates = 0;
    uint32_t changedComponentCount = 0;
    uint32_t deformedPrimitiveCount = 0;
    uint32_t correctedSampleCount = 0;
    float lastUpdateMs = 0.0f;
    float accumulatedUpdateMs = 0.0f;
};
