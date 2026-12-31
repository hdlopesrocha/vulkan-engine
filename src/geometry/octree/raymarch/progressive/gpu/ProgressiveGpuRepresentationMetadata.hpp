#pragma once

#include <cstdint>

#include "src/geometry/octree/raymarch/progressive/ProgressiveSourceIdentity.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveVersion.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuRepresentationState.hpp"

// GPU-side representation identity/validity metadata. CPU mirror bytes and the
// immutable device buffers are the payload; this value is propagated with the
// resource revision so a frame slot can never observe a version/source
// mismatch or a partially uploaded representation.
struct ProgressiveGpuRepresentationMetadata {
    ProgressiveVersion version{};
    ProgressiveSourceIdentity sourceIdentity{};
    std::uint64_t sceneBindingToken = 0u;
    std::uint64_t publicationSequence = 0u;
    std::uint64_t tableHash = 0u;
    std::uint64_t nodeCapacityBytes = 0u;
    std::uint64_t rootCapacityBytes = 0u;
    std::uint64_t lastGpuUseToken = 0u;
    std::uint32_t abiVersion = 0u;
    std::uint32_t nodeCount = 0u;
    std::uint32_t rootCount = 0u;
    bool freshBase = false;
    bool incremental = false;
    ProgressiveGpuRepresentationState state =
        ProgressiveGpuRepresentationState::Empty;

    bool initialized() const {
        return state != ProgressiveGpuRepresentationState::Empty &&
               nodeCount != 0u && rootCount != 0u;
    }
    bool published() const {
        return state == ProgressiveGpuRepresentationState::Published;
    }
    bool operator==(const ProgressiveGpuRepresentationMetadata&) const = default;
    bool operator!=(const ProgressiveGpuRepresentationMetadata&) const = default;
};
