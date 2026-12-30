#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/geometry/octree/residency/ChunkCodecOptions.hpp"
#include "src/geometry/octree/residency/ChunkEncodedPayload.hpp"
#include "src/geometry/octree/residency/ChunkFileHeader.hpp"
#include "src/geometry/octree/residency/ChunkResult.hpp"
#include "src/geometry/octree/residency/ChunkSnapshot.hpp"

// Deterministic chunk payload codec.
//
// OCTREE_GZIP:
//   canonical fixed-width little-endian preamble + pre-order records (96 B
//   each, OctreeNodeSerialized field semantics) + aligned uint32 node version
//   table, wrapped in a standard gzip stream (zlib windowBits 16+MAX_WBITS).
//   Float bit patterns are copied verbatim; signed zero and NaN payloads are
//   never normalized.
//
// SDFCMP01_NATIVE:
//   exact bytes produced by SdfCompressedSerializer::serialize, stored verbatim
//   with codec none (no gzip wrapper, no decode/re-encode, no compression
//   engine call). Validation uses SdfCompressedSerializer::deserialize.
//
// Gzip uses bounded streaming zlib contexts with configurable level and
// buffer size, independent per call; no whole-buffer stringstream helper is
// used. Decompression output is capped by the declared header size and the
// configured maximum.
class ChunkCodec {
public:
    static ChunkResult encode(const ChunkSnapshot& snapshot,
                              const ChunkCodecOptions& options,
                              ChunkEncodedPayload& out,
                              const std::atomic<bool>* cancel = nullptr);

    static ChunkResult decode(const ChunkFileHeader& header,
                              const std::uint8_t* storedPayload,
                              std::size_t storedSize,
                              const ChunkCodecOptions& options,
                              ChunkSnapshot& out,
                              const std::atomic<bool>* cancel = nullptr);

    static ChunkResult serializeCanonicalOctree(
        const ChunkSnapshot& snapshot, const ChunkCodecOptions& options,
        std::vector<std::uint8_t>& out,
        const std::atomic<bool>* cancel = nullptr);

    static ChunkResult parseCanonicalOctree(
        const std::uint8_t* data, std::size_t size,
        const ChunkFileHeader& header, const ChunkCodecOptions& options,
        ChunkSnapshot& out, const std::atomic<bool>* cancel = nullptr);

    static ChunkResult gzipCompress(const std::uint8_t* input,
                                    std::size_t inputSize, int level,
                                    std::size_t bufferBytes,
                                    std::uint64_t maxOutputBytes,
                                    std::vector<std::uint8_t>& out,
                                    const std::atomic<bool>* cancel = nullptr);

    static ChunkResult gzipDecompress(const std::uint8_t* input,
                                      std::size_t inputSize,
                                      std::size_t bufferBytes,
                                      std::uint64_t maxOutputBytes,
                                      std::vector<std::uint8_t>& out,
                                      const std::atomic<bool>* cancel = nullptr);

    static std::uint32_t crc32(const void* data, std::size_t size);
};
