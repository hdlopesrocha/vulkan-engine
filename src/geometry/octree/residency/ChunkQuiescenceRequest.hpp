#pragma once

#include <cstdint>

#include "src/geometry/octree/residency/ChunkKey.hpp"

// Stable, copyable descriptor passed to ChunkExternalConsumerGate. It carries
// no manager pointer, renderer pointer, OctreeNode pointer or Vulkan handle:
// only the durable chunk identity and the CPU generations captured when the
// page-out request was reserved.
struct ChunkQuiescenceRequest {
    std::uint64_t requestId = 0;
    ChunkKey key;
    std::uint64_t generation = 0;
    std::uint64_t treeGeneration = 0;
};
