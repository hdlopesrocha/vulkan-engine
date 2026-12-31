#pragma once

#include <cstdint>

#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuRepresentationMetadata.hpp"

struct ProgressiveGpuRetiredRepresentation {
    ProgressiveGpuRepresentationMetadata metadata{};
    std::uint64_t remainingFrameUses = 0u;
    std::uint64_t retiredSequence = 0u;
};
