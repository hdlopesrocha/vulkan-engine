#pragma once

#include <cstdint>

struct SdfSymbolDictionaryStats {
    uint32_t symbolCount = 0;
    uint32_t instanceCount = 0;
    uint32_t reuseCount = 0;
    uint64_t symbolBytes = 0;
    uint64_t instanceBytes = 0;
    uint64_t candidateChecks = 0;
    uint64_t bucketQueries = 0;
    float averageReconstructionError = 0.0f;
    float maximumReconstructionError = 0.0f;
};
