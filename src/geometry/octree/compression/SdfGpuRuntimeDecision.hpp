#pragma once

#include <cstdint>

// Cost-model result for one template: evaluate the native compressed payload
// directly or expand it to a dense lattice before GPU upload.
struct SdfGpuRuntimeDecision {
    bool predecoded = false;
    uint32_t predecodeResolution = 8;
    float directEvalCost = 1.0f;
    float predecodedEvalCost = 1.0f;
    float directMemoryAccessCost = 1.0f;
    uint64_t directBytes = 0;
    uint64_t predecodedBytes = 0;
};
