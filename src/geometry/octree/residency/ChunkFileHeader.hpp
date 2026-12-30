#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "src/geometry/octree/residency/ChunkCodecId.hpp"
#include "src/geometry/octree/residency/ChunkPayloadKind.hpp"
#include "src/geometry/octree/residency/ChunkResult.hpp"

// Fixed-size, explicitly little-endian chunk container header. The header is
// always written and parsed field by field (never as a raw host struct), so
// padding, alignment and host endianness never leak into the durable format.
class ChunkFileHeader {
public:
    static constexpr const char* kMagic = "VKCHNK01";
    static constexpr std::size_t kMagicBytes = 8;
    static constexpr std::uint32_t kContainerVersion = 1;
    static constexpr std::uint32_t kFixedHeaderBytes = 136;
    static constexpr std::uint32_t kFlagHasNodeVersions = 1u;
    static constexpr std::uint32_t kKnownFlags = kFlagHasNodeVersions;
    static constexpr std::uint32_t kGzipWindowBits = 16 + 15;
    static constexpr std::size_t kOctreePreambleBytes = 48;

    struct Spec {
        std::uint32_t containerVersion = kContainerVersion;
        std::uint32_t flags = 0;
        ChunkPayloadKind payloadKind = ChunkPayloadKind::OctreeGzip;
        std::uint32_t payloadVersion = 1;
        std::uint32_t layerId = 0;
        std::uint32_t chunkLevel = 0;
        std::int32_t gridX = 0;
        std::int32_t gridY = 0;
        std::int32_t gridZ = 0;
        glm::vec3 cubeMin{0.0f};
        float cubeLength = 0.0f;
        std::uint64_t worldIdHash = 0;
        std::uint64_t chunkRevision = 0;
        std::uint64_t nodeCount = 0;
        std::uint64_t uncompressedBytes = 0;
        std::uint64_t storedBytes = 0;
        ChunkCodecId codec = ChunkCodecId::Gzip;
        std::uint32_t codecFlags = 0;
        std::uint32_t payloadCrc32 = 0;
        std::uint32_t headerCrc32 = 0;
        std::array<std::uint32_t, 4> reserved{};
    };

    ChunkFileHeader();

    static ChunkFileHeader fromSpec(const Spec& spec);
    const Spec& spec() const { return spec_; }
    std::uint32_t headerCrc32() const { return spec_.headerCrc32; }
    std::uint32_t headerBytes() const { return kFixedHeaderBytes; }

    // Encodes the fixed header (136 bytes). Header CRC is always included.
    std::vector<std::uint8_t> encode() const;

    // Decodes and validates header structure, magic/version/header size,
    // flags, kind/codec combinations, codec flags, reserved fields, payload
    // version policy and header CRC. Does not allocate or inspect the payload.
    static ChunkResult decode(const std::uint8_t* data, std::size_t size,
                              ChunkFileHeader& out);

    // True when headerBytes + storedBytes fits in uint64 and size_t.
    bool totalBytes(std::uint64_t& outBytes) const;

private:
    Spec spec_;
};
