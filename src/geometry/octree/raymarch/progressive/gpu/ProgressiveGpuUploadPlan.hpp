#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/geometry/octree/raymarch/progressive/ProgressiveSourceIdentity.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveVersion.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuPlanFallbackReason.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuUploadOperation.hpp"

// Deterministic GPU upload plan derived from exact comparison of the actual
// ProgressiveTableBuilder output against the currently tracked CPU mirror.
struct ProgressiveGpuUploadPlan {
    ProgressiveVersion targetVersion{};
    ProgressiveSourceIdentity targetSourceIdentity{};
    std::uint32_t abiVersion = 0u;
    std::uint32_t nodeCount = 0u;
    std::uint32_t rootCount = 0u;
    std::uint32_t baseNodeCount = 0u;
    std::uint32_t baseRootCount = 0u;
    std::uint64_t nodeBytes = 0u;
    std::uint64_t rootBytes = 0u;
    std::uint64_t baseNodeBytes = 0u;
    std::uint64_t baseRootBytes = 0u;
    std::uint64_t changedBytes = 0u;
    std::uint64_t avoidedBytes = 0u;
    std::uint32_t nodeRangeCount = 0u;
    std::uint32_t rootRangeCount = 0u;
    bool fullReplacement = false;
    bool noOp = false;
    ProgressiveGpuPlanFallbackReason fallbackReason =
        ProgressiveGpuPlanFallbackReason::None;
    std::vector<ProgressiveGpuUploadOperation> operations;
    std::string diagnostic;

    std::uint64_t totalTargetBytes() const { return nodeBytes + rootBytes; }
    std::uint64_t totalBaseBytes() const {
        return baseNodeBytes + baseRootBytes;
    }
    bool hasOperations() const { return !operations.empty(); }
};
