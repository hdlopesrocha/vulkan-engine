#pragma once

#include <cstdint>
#include <string>

#include "src/geometry/octree/raymarch/progressive/ProgressiveRaymarchTableValidationStatus.hpp"

struct ProgressiveRaymarchTableValidationResult {
    ProgressiveRaymarchTableValidationStatus status =
        ProgressiveRaymarchTableValidationStatus::Ok;
    bool valid = false;
    std::string message;
    std::uint32_t nodeCount = 0u;
    std::uint32_t rootCount = 0u;
    std::uint32_t reachableNodes = 0u;
    std::uint32_t surfaceChildLinks = 0u;
    std::uint32_t nonSurfaceChildSlots = 0u;
    std::uint32_t prunedChildSlots = 0u;
    std::uint32_t maxDepth = 0u;
    std::int32_t failingRoot = -1;
    std::uint32_t failingNode = 0u;
    std::int32_t failingSlot = -1;
};
