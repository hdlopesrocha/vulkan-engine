#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "src/geometry/octree/raymarch/progressive/ProgressiveSourceIdentity.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveVersion.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuUploadOperationKind.hpp"

// One deterministic upload operation. The source is an immutable owned byte
// vector (never a pointer into a mutable CPU table/scene/octree/chunk). Node
// ranges offset into the node storage buffer; root ranges offset into the root
// storage buffer.
struct ProgressiveGpuUploadOperation {
    ProgressiveGpuUploadOperationKind kind =
        ProgressiveGpuUploadOperationKind::NodeFull;
    std::uint32_t index = 0u;
    std::uint64_t offset = 0u;
    std::uint64_t size = 0u;
    std::uint64_t requiredAlignment = 16u;
    ProgressiveVersion targetVersion{};
    ProgressiveSourceIdentity targetSourceIdentity{};
    std::shared_ptr<const std::vector<std::uint8_t>> data;

    bool isNode() const {
        return kind == ProgressiveGpuUploadOperationKind::NodeFull ||
               kind == ProgressiveGpuUploadOperationKind::NodeRange;
    }
    bool isRoot() const {
        return kind == ProgressiveGpuUploadOperationKind::RootFull ||
               kind == ProgressiveGpuUploadOperationKind::RootRange;
    }
    bool validData() const {
        return data && data->size() == size;
    }
};
