#pragma once

#include <cstdint>
#include <vector>

#include "src/geometry/octree/raymarch/progressive/ProgressiveSourceIdentity.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveVersion.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuUploadOperation.hpp"

struct ProgressiveGpuUploadBatch {
    std::uint64_t id = 0u;
    ProgressiveVersion targetVersion{};
    ProgressiveSourceIdentity targetSourceIdentity{};
    std::vector<ProgressiveGpuUploadOperation> operations;
    std::uint64_t bytes = 0u;
    std::uint64_t completionToken = 0u;
    bool submitted = false;
};
