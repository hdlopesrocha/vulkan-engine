#pragma once

#include <cstddef>
#include <cstdint>

// Stable durable identity of one octree chunk. Every field is a plain integer:
// no pointer, allocator index, wall-clock value or float filename ever enters
// the identity. The manifest defines the canonical spatial lattice the grid
// coordinates refer to.
struct ChunkKey {
    std::uint64_t worldIdHash = 0;
    std::uint32_t layerId = 0;
    std::int32_t gridX = 0;
    std::int32_t gridY = 0;
    std::int32_t gridZ = 0;
    std::uint32_t chunkLevel = 0;

    bool operator==(const ChunkKey& other) const = default;
    bool operator!=(const ChunkKey& other) const = default;
    bool operator<(const ChunkKey& other) const;
    bool operator>(const ChunkKey& other) const { return other < *this; }
    bool operator<=(const ChunkKey& other) const { return !(other < *this); }
    bool operator>=(const ChunkKey& other) const { return !(*this < other); }

    // Deterministic FNV-1a hash over the little-endian field encoding. Used
    // for shard directories and in-memory maps; stable across runs and hosts.
    std::uint64_t stableHash() const;

    struct Hash {
        std::size_t operator()(const ChunkKey& key) const {
            return static_cast<std::size_t>(key.stableHash());
        }
    };
};
