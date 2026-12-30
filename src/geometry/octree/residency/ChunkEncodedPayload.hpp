#pragma once

#include <cstdint>
#include <vector>

#include "src/geometry/octree/residency/ChunkCodecId.hpp"
#include "src/geometry/octree/residency/ChunkPayloadKind.hpp"

// Result of encoding a snapshot: the exact stored payload bytes plus the
// header fields that describe them. `storedBytes` is compressed for
// OCTREE_GZIP and verbatim SDFCMP01 bytes for SDFCMP01_NATIVE.
struct ChunkEncodedPayload {
    ChunkPayloadKind payloadKind = ChunkPayloadKind::OctreeGzip;
    std::uint32_t payloadVersion = 1;
    ChunkCodecId codec = ChunkCodecId::Gzip;
    std::uint32_t codecFlags = 0;
    std::uint64_t nodeCount = 0;
    std::uint64_t uncompressedBytes = 0;
    std::uint32_t payloadCrc32 = 0;
    bool hasNodeVersions = false;
    std::vector<std::uint8_t> storedBytes;

    std::uint64_t estimatedBytes() const {
        return sizeof(ChunkEncodedPayload) + storedBytes.size();
    }
};
