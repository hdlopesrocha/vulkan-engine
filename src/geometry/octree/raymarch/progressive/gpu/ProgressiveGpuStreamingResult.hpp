#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuStreamingStatus.hpp"

struct ProgressiveGpuStreamingResult {
    ProgressiveGpuStreamingStatus status = ProgressiveGpuStreamingStatus::Ok;
    std::size_t operationsPlanned = 0u;
    std::size_t operationsSubmitted = 0u;
    std::size_t batchesSubmitted = 0u;
    std::size_t batchesCompleted = 0u;
    std::size_t uploadBytesSubmitted = 0u;
    std::size_t stagingBytesUsed = 0u;
    std::size_t deferredByBudget = 0u;
    std::size_t deferredByOutstandingCap = 0u;
    std::size_t supersededPending = 0u;
    std::size_t cancelledPending = 0u;
    std::size_t failureCount = 0u;
    std::size_t publications = 0u;
    std::size_t noOpPublications = 0u;
    std::size_t retiredCreated = 0u;
    std::size_t retiredFinalized = 0u;
    std::size_t publicationsDeferredByRetiredCap = 0u;
    std::size_t sourceInvalidations = 0u;
    std::size_t activeFrameUses = 0u;
    std::uint64_t planChangedBytes = 0u;
    std::uint64_t planAvoidedBytes = 0u;
    std::uint64_t publicationSequence = 0u;
    std::vector<std::uint64_t> submittedBatchIds;
};
