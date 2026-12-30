#pragma once

#include <cstddef>
#include <cstdint>

#include "src/geometry/octree/residency/ChunkError.hpp"

// Per-chunk codec limits and streaming gzip settings. Limits are enforced
// before allocations/inflation so untrusted files cannot cause unbounded
// memory growth. Compression level and buffer size affect speed only; every
// standard gzip decoder can read any level.
struct ChunkCodecOptions {
    int gzipLevel = 6;
    std::size_t gzipBufferBytes = 64u * 1024u;
    std::uint64_t maxUncompressedBytes = 8ull << 20;
    std::uint64_t maxStoredBytes = 16ull << 20;
    std::uint64_t maxSnapshotBytes = 8ull << 20;
    std::uint64_t maxNodeCount = 1024ull * 1024ull;

    ChunkError validate() const;
};
