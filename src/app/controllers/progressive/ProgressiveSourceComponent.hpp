#pragma once

#include <cstdint>

#include "src/geometry/octree/residency/ChunkKey.hpp"

// One exact chunk source component contributing to a progressive source
// identity. Values only; no Octree/node/manager pointers.
struct ProgressiveSourceComponent {
    ChunkKey key;
    std::uint64_t treeGeneration = 0;
    std::uint64_t revision = 0;

    bool operator==(const ProgressiveSourceComponent&) const = default;
    bool operator!=(const ProgressiveSourceComponent&) const = default;
};
