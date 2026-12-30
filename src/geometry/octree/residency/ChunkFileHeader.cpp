#include "src/geometry/octree/residency/ChunkFileHeader.hpp"

#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <limits>
#include <string>

#include "src/geometry/octree/compression/SdfCompressedSerializer.hpp"
#include "src/geometry/octree/residency/detail/ChunkByteIo.hpp"
#include "src/geometry/octree/residency/detail/ChunkChecksum.hpp"

namespace {

std::vector<std::uint8_t> encodeHeader(const ChunkFileHeader::Spec& spec,
                                       std::uint32_t headerCrc) {
    std::vector<std::uint8_t> bytes;
    bytes.reserve(ChunkFileHeader::kFixedHeaderBytes);
    ChunkByteIo::putBytes(bytes, ChunkFileHeader::kMagic, 8);
    ChunkByteIo::putU32(bytes, spec.containerVersion);
    ChunkByteIo::putU32(bytes, ChunkFileHeader::kFixedHeaderBytes);
    ChunkByteIo::putU32(bytes, spec.flags);
    ChunkByteIo::putU32(bytes, static_cast<std::uint32_t>(spec.payloadKind));
    ChunkByteIo::putU32(bytes, spec.payloadVersion);
    ChunkByteIo::putU32(bytes, spec.layerId);
    ChunkByteIo::putU32(bytes, spec.chunkLevel);
    ChunkByteIo::putI32(bytes, spec.gridX);
    ChunkByteIo::putI32(bytes, spec.gridY);
    ChunkByteIo::putI32(bytes, spec.gridZ);
    ChunkByteIo::putF32Bits(bytes, std::bit_cast<std::uint32_t>(spec.cubeMin.x));
    ChunkByteIo::putF32Bits(bytes, std::bit_cast<std::uint32_t>(spec.cubeMin.y));
    ChunkByteIo::putF32Bits(bytes, std::bit_cast<std::uint32_t>(spec.cubeMin.z));
    ChunkByteIo::putF32Bits(bytes, std::bit_cast<std::uint32_t>(spec.cubeLength));
    ChunkByteIo::putU64(bytes, spec.worldIdHash);
    ChunkByteIo::putU64(bytes, spec.chunkRevision);
    ChunkByteIo::putU64(bytes, spec.nodeCount);
    ChunkByteIo::putU64(bytes, spec.uncompressedBytes);
    ChunkByteIo::putU64(bytes, spec.storedBytes);
    ChunkByteIo::putU32(bytes, static_cast<std::uint32_t>(spec.codec));
    ChunkByteIo::putU32(bytes, spec.codecFlags);
    ChunkByteIo::putU32(bytes, spec.payloadCrc32);
    ChunkByteIo::putU32(bytes, headerCrc);
    for (std::uint32_t reserved : spec.reserved)
        ChunkByteIo::putU32(bytes, reserved);
    return bytes;
}

} // namespace

ChunkFileHeader::ChunkFileHeader() = default;

ChunkFileHeader ChunkFileHeader::fromSpec(const Spec& spec) {
    ChunkFileHeader header;
    header.spec_ = spec;
    header.spec_.headerCrc32 = 0;
    std::vector<std::uint8_t> bytes = encodeHeader(header.spec_, 0u);
    header.spec_.headerCrc32 = ChunkChecksum::crc32(bytes.data(), bytes.size());
    return header;
}

std::vector<std::uint8_t> ChunkFileHeader::encode() const {
    return encodeHeader(spec_, spec_.headerCrc32);
}

bool ChunkFileHeader::totalBytes(std::uint64_t& outBytes) const {
    if (spec_.storedBytes >
        std::numeric_limits<std::uint64_t>::max() - kFixedHeaderBytes)
        return false;
    outBytes = static_cast<std::uint64_t>(kFixedHeaderBytes) + spec_.storedBytes;
    return true;
}

ChunkResult ChunkFileHeader::decode(const std::uint8_t* data, std::size_t size,
                                    ChunkFileHeader& out) {
    const auto fail = [](ChunkErrorCode code, const char* message) {
        return ChunkResult::fail(code, message);
    };
    if (data == nullptr) return fail(ChunkErrorCode::InvalidArgument, "null header data");
    if (size < 8u) return fail(ChunkErrorCode::HeaderTruncated, "truncated chunk header magic");
    if (std::memcmp(data, kMagic, 8) != 0)
        return fail(ChunkErrorCode::HeaderInvalid, "invalid chunk header magic");
    if (size < kFixedHeaderBytes)
        return fail(ChunkErrorCode::HeaderTruncated, "truncated fixed chunk header");

    ChunkFileHeader::Spec spec;
    std::size_t offset = 8;
    std::uint32_t headerBytes = 0;
    std::uint32_t rawKind = 0;
    std::uint32_t rawCodec = 0;
    std::uint32_t storedHeaderCrc = 0;
    std::uint32_t cubeMinX = 0, cubeMinY = 0, cubeMinZ = 0, cubeLenBits = 0;
    ChunkByteIo::getU32(data, size, offset, spec.containerVersion);
    ChunkByteIo::getU32(data, size, offset, headerBytes);
    ChunkByteIo::getU32(data, size, offset, spec.flags);
    ChunkByteIo::getU32(data, size, offset, rawKind);
    ChunkByteIo::getU32(data, size, offset, spec.payloadVersion);
    ChunkByteIo::getU32(data, size, offset, spec.layerId);
    ChunkByteIo::getU32(data, size, offset, spec.chunkLevel);
    ChunkByteIo::getI32(data, size, offset, spec.gridX);
    ChunkByteIo::getI32(data, size, offset, spec.gridY);
    ChunkByteIo::getI32(data, size, offset, spec.gridZ);
    ChunkByteIo::getU32(data, size, offset, cubeMinX);
    ChunkByteIo::getU32(data, size, offset, cubeMinY);
    ChunkByteIo::getU32(data, size, offset, cubeMinZ);
    ChunkByteIo::getU32(data, size, offset, cubeLenBits);
    ChunkByteIo::getU64(data, size, offset, spec.worldIdHash);
    ChunkByteIo::getU64(data, size, offset, spec.chunkRevision);
    ChunkByteIo::getU64(data, size, offset, spec.nodeCount);
    ChunkByteIo::getU64(data, size, offset, spec.uncompressedBytes);
    ChunkByteIo::getU64(data, size, offset, spec.storedBytes);
    ChunkByteIo::getU32(data, size, offset, rawCodec);
    ChunkByteIo::getU32(data, size, offset, spec.codecFlags);
    ChunkByteIo::getU32(data, size, offset, spec.payloadCrc32);
    ChunkByteIo::getU32(data, size, offset, storedHeaderCrc);
    for (std::uint32_t& reserved : spec.reserved)
        ChunkByteIo::getU32(data, size, offset, reserved);

    spec.cubeMin.x = std::bit_cast<float>(cubeMinX);
    spec.cubeMin.y = std::bit_cast<float>(cubeMinY);
    spec.cubeMin.z = std::bit_cast<float>(cubeMinZ);
    spec.cubeLength = std::bit_cast<float>(cubeLenBits);
    spec.headerCrc32 = storedHeaderCrc;

    if (headerBytes != kFixedHeaderBytes)
        return fail(ChunkErrorCode::HeaderInvalid, "chunk header size mismatch");
    if (spec.containerVersion != kContainerVersion)
        return fail(ChunkErrorCode::UnsupportedContainerVersion,
                    "unsupported chunk container version");
    for (std::uint32_t reserved : spec.reserved) {
        if (reserved != 0u)
            return fail(ChunkErrorCode::HeaderInvalid,
                        "non-zero reserved header field");
    }
    std::array<std::uint8_t, kFixedHeaderBytes> crcBytes{};
    std::memcpy(crcBytes.data(), data, kFixedHeaderBytes);
    crcBytes[116] = 0;
    crcBytes[117] = 0;
    crcBytes[118] = 0;
    crcBytes[119] = 0;
    const std::uint32_t computedCrc =
        ChunkChecksum::crc32(crcBytes.data(), crcBytes.size());
    if (computedCrc != storedHeaderCrc)
        return fail(ChunkErrorCode::HeaderChecksumMismatch,
                    "chunk header CRC32 mismatch");
    if ((spec.flags & ~kKnownFlags) != 0u)
        return fail(ChunkErrorCode::UnsupportedFlags,
                    "unknown chunk header flags");
    if (rawKind > static_cast<std::uint32_t>(ChunkPayloadKind::SdfCmp01Native))
        return fail(ChunkErrorCode::UnsupportedPayloadKind,
                    "unsupported chunk payload kind");
    spec.payloadKind = static_cast<ChunkPayloadKind>(rawKind);
    if (rawCodec > static_cast<std::uint32_t>(ChunkCodecId::Gzip))
        return fail(ChunkErrorCode::UnsupportedCodec,
                    "unsupported chunk compression codec");
    spec.codec = static_cast<ChunkCodecId>(rawCodec);

    const bool octree = spec.payloadKind == ChunkPayloadKind::OctreeGzip;
    if (octree) {
        if (spec.payloadVersion != 1u)
            return fail(ChunkErrorCode::UnsupportedPayloadVersion,
                        "unsupported OCTREE_GZIP payload version");
        if (spec.codec != ChunkCodecId::Gzip)
            return fail(ChunkErrorCode::UnsupportedCodec,
                        "OCTREE_GZIP requires the gzip codec");
        if (spec.flags != kFlagHasNodeVersions)
            return fail(ChunkErrorCode::UnsupportedFlags,
                        "OCTREE_GZIP header must declare the node version table");
        const std::uint32_t level = spec.codecFlags & 0xFFu;
        const std::uint32_t window = (spec.codecFlags >> 8u) & 0xFFu;
        if ((spec.codecFlags & ~0xFFFFu) != 0u || level < 1u || level > 9u ||
            window != kGzipWindowBits)
            return fail(ChunkErrorCode::HeaderInvalid,
                        "invalid gzip codec flags");
        if (spec.storedBytes == 0u)
            return fail(ChunkErrorCode::HeaderInvalid,
                        "OCTREE_GZIP stored payload cannot be empty");
        if (spec.uncompressedBytes < kOctreePreambleBytes)
            return fail(ChunkErrorCode::HeaderInvalid,
                        "declared octree payload is smaller than its preamble");
    } else {
        if (spec.payloadVersion < 1u ||
            spec.payloadVersion > SdfCompressedSerializer::kVersion)
            return fail(ChunkErrorCode::UnsupportedPayloadVersion,
                        "unsupported SDFCMP01_NATIVE payload version");
        if (spec.codec != ChunkCodecId::None)
            return fail(ChunkErrorCode::UnsupportedCodec,
                        "SDFCMP01_NATIVE must use codec none");
        if (spec.flags != 0u || spec.codecFlags != 0u)
            return fail(ChunkErrorCode::UnsupportedFlags,
                        "SDFCMP01_NATIVE must not set flags or codec flags");
        if (spec.storedBytes != spec.uncompressedBytes)
            return fail(ChunkErrorCode::SizeMismatch,
                        "SDFCMP01_NATIVE stored/uncompressed sizes differ");
        if (spec.storedBytes == 0u)
            return fail(ChunkErrorCode::HeaderInvalid,
                        "SDFCMP01_NATIVE payload cannot be empty");
        if (spec.nodeCount != 0u)
            return fail(ChunkErrorCode::HeaderInvalid,
                        "SDFCMP01_NATIVE header nodeCount must be zero");
    }
    if (!std::isfinite(spec.cubeMin.x) || !std::isfinite(spec.cubeMin.y) ||
        !std::isfinite(spec.cubeMin.z) || !std::isfinite(spec.cubeLength) ||
        spec.cubeLength <= 0.0f)
        return fail(ChunkErrorCode::BoundsMismatch,
                    "chunk header cube bounds are invalid");
    if (spec.storedBytes >
        std::numeric_limits<std::uint64_t>::max() - kFixedHeaderBytes)
        return fail(ChunkErrorCode::SizeOverflow,
                    "chunk header payload length overflows file size");

    ChunkFileHeader header;
    header.spec_ = spec;
    out = header;
    return ChunkResult::ok();
}
