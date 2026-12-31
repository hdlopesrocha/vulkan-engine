#pragma once

#include <cstdint>

#include "src/geometry/octree/raymarch/progressive/ProgressiveVersion.hpp"

struct ProgressiveGpuFrameSlot {
    std::uint32_t slot = 0u;
    bool bound = false;
    std::uint64_t publicationSequence = 0u;
    std::uint64_t useToken = 0u;
    ProgressiveVersion version{};
};
