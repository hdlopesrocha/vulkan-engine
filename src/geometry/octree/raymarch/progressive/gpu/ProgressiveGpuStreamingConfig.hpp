#pragma once

#include <cstddef>
#include <cstdint>

// Explicit bounded Task F policy. Defaults follow actual repository limits:
// maxNodeRecords/maxRootRecords match the production raymarch renderer's hard
// caps (7,340,032 nodes x 96 B, 32 roots x 48 B); byte budgets cover one full
// production table upload while still bounding every pump.
struct ProgressiveGpuStreamingConfig {
    std::size_t maxNodes = 7'340'032u;
    std::size_t maxRoots = 32u;
    std::size_t maxUploadOpsPerPump = 512u;
    std::size_t maxUploadBytesPerPump = 768ull * 1024ull * 1024ull;
    std::size_t maxOutstandingBatches = 8u;
    std::size_t maxStagingBytes = 1024ull * 1024ull * 1024ull;
    std::size_t maxStagingBlocks = 4096u;
    std::size_t maxUnpublishedRepresentations = 2u;
    std::size_t maxRetiredRepresentations = 8u;
    double fullReplacementByteFraction = 0.75;
    std::size_t maxIncrementalRanges = 256u;
    std::size_t coalesceGapBytes = 4096u;
};
