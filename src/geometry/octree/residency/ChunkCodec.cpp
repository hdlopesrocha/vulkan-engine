#include "src/geometry/octree/residency/ChunkCodec.hpp"

#include <algorithm>
#include <bit>
#include <cstring>
#include <limits>
#include <string>

#include <zlib.h>

#include "src/geometry/octree/compression/SdfCompressedSerializer.hpp"
#include "src/geometry/octree/residency/detail/ChunkByteIo.hpp"
#include "src/geometry/octree/residency/detail/ChunkChecksum.hpp"

namespace {

constexpr const char kOctreePayloadMagic[8] = {'V', 'K', 'O', 'C', 'T', '0', '0', '1'};
constexpr std::uint32_t kOctreePayloadVersion = 1u;
constexpr std::uint32_t kPayloadFlagVersionTable = 1u << 0;
constexpr std::uint32_t kPayloadFlagPreorder = 1u << 1;
constexpr std::uint32_t kOctreeRequiredFlags = kPayloadFlagVersionTable |
                                               kPayloadFlagPreorder;

bool cancelled(const std::atomic<bool>* cancel) {
    return cancel != nullptr && cancel->load(std::memory_order_relaxed);
}

ChunkResult failed(ChunkErrorCode code, const std::string& message,
                   const ChunkSnapshot& snapshot) {
    return ChunkResult::fail(code, message, snapshot.key, snapshot.revision);
}

ChunkKey keyFromHeader(const ChunkFileHeader::Spec& spec) {
    ChunkKey key;
    key.worldIdHash = spec.worldIdHash;
    key.layerId = spec.layerId;
    key.chunkLevel = spec.chunkLevel;
    key.gridX = spec.gridX;
    key.gridY = spec.gridY;
    key.gridZ = spec.gridZ;
    return key;
}

ChunkResult failureForHeader(ChunkErrorCode code, const std::string& message,
                             const ChunkFileHeader::Spec& spec) {
    return ChunkResult::fail(code, message, keyFromHeader(spec),
                             spec.chunkRevision);
}

void encodeRecord(const ChunkNodeRecord& record, std::vector<std::uint8_t>& out) {
    for (std::uint32_t bits : record.sdfBits) ChunkByteIo::putU32(out, bits);
    for (std::uint32_t child : record.children) {
        ChunkByteIo::putU32(
            out, child == ChunkNodeRecord::kNoChild ? 0u : child);
    }
    ChunkByteIo::putI32(out, record.brushIndex);
    ChunkByteIo::putI32(out, record.textureType);
    ChunkByteIo::putU32(out, record.dataBits[0]);
    ChunkByteIo::putU32(out, record.dataBits[1]);
    ChunkByteIo::putU32(out, record.hsvBits[0]);
    ChunkByteIo::putU32(out, record.hsvBits[1]);
    ChunkByteIo::putU32(out, record.hsvBits[2]);
    ChunkByteIo::putU8(out, record.bits);
    ChunkByteIo::putU8(out, record.lod);
    ChunkByteIo::putU8(out, record.chunkLod);
    ChunkByteIo::putU8(out, 0u); // explicit reserved padding byte
}

bool decodeRecord(const std::uint8_t* data, std::size_t size, std::size_t& offset,
                  ChunkNodeRecord& record) {
    for (std::uint32_t& bits : record.sdfBits) {
        if (!ChunkByteIo::getU32(data, size, offset, bits)) return false;
    }
    for (std::uint32_t& child : record.children) {
        std::uint32_t serialized = 0;
        if (!ChunkByteIo::getU32(data, size, offset, serialized)) return false;
        child = serialized == 0u ? ChunkNodeRecord::kNoChild : serialized;
    }
    if (!ChunkByteIo::getI32(data, size, offset, record.brushIndex) ||
        !ChunkByteIo::getI32(data, size, offset, record.textureType) ||
        !ChunkByteIo::getU32(data, size, offset, record.dataBits[0]) ||
        !ChunkByteIo::getU32(data, size, offset, record.dataBits[1]) ||
        !ChunkByteIo::getU32(data, size, offset, record.hsvBits[0]) ||
        !ChunkByteIo::getU32(data, size, offset, record.hsvBits[1]) ||
        !ChunkByteIo::getU32(data, size, offset, record.hsvBits[2]))
        return false;
    std::uint8_t reserved = 0;
    if (!ChunkByteIo::getU8(data, size, offset, record.bits) ||
        !ChunkByteIo::getU8(data, size, offset, record.lod) ||
        !ChunkByteIo::getU8(data, size, offset, record.chunkLod) ||
        !ChunkByteIo::getU8(data, size, offset, reserved))
        return false;
    return reserved == 0u;
}

} // namespace

std::uint32_t ChunkCodec::crc32(const void* data, std::size_t size) {
    return ChunkChecksum::crc32(data, size);
}

ChunkResult ChunkCodec::serializeCanonicalOctree(
    const ChunkSnapshot& snapshot, const ChunkCodecOptions& options,
    std::vector<std::uint8_t>& out, const std::atomic<bool>* cancel) {
    out.clear();
    if (snapshot.payloadKind != ChunkPayloadKind::OctreeGzip) {
        return failed(ChunkErrorCode::UnsupportedPayloadKind,
                      "canonical octree serializer requires OCTREE_GZIP snapshot",
                      snapshot);
    }
    ChunkError validation = snapshot.validate();
    if (!validation.ok()) return ChunkResult::fail(validation);
    if (snapshot.estimatedBytes() > options.maxSnapshotBytes) {
        return failed(ChunkErrorCode::SizeLimitExceeded,
                      "snapshot exceeds configured maxSnapshotBytes", snapshot);
    }
    if (static_cast<std::uint64_t>(snapshot.nodes.size()) >
        options.maxNodeCount) {
        return failed(ChunkErrorCode::NodeCountLimitExceeded,
                      "snapshot node count exceeds configured maxNodeCount",
                      snapshot);
    }
    if (snapshot.nodes.size() >
        static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max())) {
        return failed(ChunkErrorCode::SizeLimitExceeded,
                      "snapshot node count exceeds uint32 range", snapshot);
    }
    const std::uint64_t nodeCount =
        static_cast<std::uint64_t>(snapshot.nodes.size());
    // Checked arithmetic for preamble + records + version table.
    const std::uint64_t recordBytes = nodeCount * ChunkNodeRecord::kSerializedBytes;
    const std::uint64_t versionBytes = nodeCount * sizeof(std::uint32_t);
    if (recordBytes > std::numeric_limits<std::uint64_t>::max() -
                          nodeCount * sizeof(std::uint32_t)) {
        return failed(ChunkErrorCode::SizeOverflow,
                      "canonical octree payload size overflows", snapshot);
    }
    const std::uint64_t totalBytes =
        ChunkFileHeader::kOctreePreambleBytes + recordBytes + versionBytes;
    if (totalBytes > options.maxUncompressedBytes) {
        return failed(ChunkErrorCode::SizeLimitExceeded,
                      "canonical octree payload exceeds maxUncompressedBytes",
                      snapshot);
    }
    out.reserve(static_cast<std::size_t>(totalBytes));
    ChunkByteIo::putBytes(out, kOctreePayloadMagic, 8);
    ChunkByteIo::putU32(out, kOctreePayloadVersion);
    ChunkByteIo::putU32(out, static_cast<std::uint32_t>(nodeCount));
    ChunkByteIo::putU32(out, 0u); // root record index
    ChunkByteIo::putU32(out, kOctreeRequiredFlags);
    ChunkByteIo::putU32(out, 0u); // reserved
    ChunkByteIo::putF32Bits(out, std::bit_cast<std::uint32_t>(snapshot.cubeMin.x));
    ChunkByteIo::putF32Bits(out, std::bit_cast<std::uint32_t>(snapshot.cubeMin.y));
    ChunkByteIo::putF32Bits(out, std::bit_cast<std::uint32_t>(snapshot.cubeMin.z));
    ChunkByteIo::putF32Bits(out, std::bit_cast<std::uint32_t>(snapshot.cubeLength));
    ChunkByteIo::putU32(out, 0u); // reserved2
    for (const ChunkNodeRecord& record : snapshot.nodes) {
        if (cancelled(cancel))
            return failed(ChunkErrorCode::Cancelled,
                          "canonical serialization cancelled", snapshot);
        encodeRecord(record, out);
    }
    for (std::uint32_t version : snapshot.nodeVersions)
        ChunkByteIo::putU32(out, version);
    if (out.size() != totalBytes) {
        return failed(ChunkErrorCode::InternalError,
                      "canonical payload size mismatch", snapshot);
    }
    return ChunkResult::ok();
}

ChunkResult ChunkCodec::parseCanonicalOctree(
    const std::uint8_t* data, std::size_t size, const ChunkFileHeader& header,
    const ChunkCodecOptions& options, ChunkSnapshot& out,
    const std::atomic<bool>* cancel) {
    const ChunkFileHeader::Spec& spec = header.spec();
    if (data == nullptr)
        return failureForHeader(ChunkErrorCode::PayloadTruncated,
                                "null canonical payload", spec);
    if (size < ChunkFileHeader::kOctreePreambleBytes)
        return failureForHeader(ChunkErrorCode::PayloadTruncated,
                                "canonical payload preamble is truncated", spec);
    if (std::memcmp(data, kOctreePayloadMagic, 8) != 0)
        return failureForHeader(ChunkErrorCode::PayloadCorrupt,
                                "invalid canonical octree payload magic", spec);
    std::size_t offset = 8;
    std::uint32_t payloadVersion = 0;
    std::uint32_t nodeCount = 0;
    std::uint32_t rootIndex = 0;
    std::uint32_t flags = 0;
    std::uint32_t reserved = 0;
    std::uint32_t cubeX = 0, cubeY = 0, cubeZ = 0, cubeLen = 0, reserved2 = 0;
    ChunkByteIo::getU32(data, size, offset, payloadVersion);
    ChunkByteIo::getU32(data, size, offset, nodeCount);
    ChunkByteIo::getU32(data, size, offset, rootIndex);
    ChunkByteIo::getU32(data, size, offset, flags);
    ChunkByteIo::getU32(data, size, offset, reserved);
    ChunkByteIo::getU32(data, size, offset, cubeX);
    ChunkByteIo::getU32(data, size, offset, cubeY);
    ChunkByteIo::getU32(data, size, offset, cubeZ);
    ChunkByteIo::getU32(data, size, offset, cubeLen);
    ChunkByteIo::getU32(data, size, offset, reserved2);
    if (payloadVersion != kOctreePayloadVersion)
        return failureForHeader(ChunkErrorCode::UnsupportedPayloadVersion,
                                "unsupported canonical octree payload version",
                                spec);
    if (rootIndex != 0u)
        return failureForHeader(ChunkErrorCode::PayloadCorrupt,
                                "canonical octree root index must be zero", spec);
    if (flags != kOctreeRequiredFlags)
        return failureForHeader(ChunkErrorCode::UnsupportedFlags,
                                "unsupported canonical octree payload flags", spec);
    if (reserved != 0u || reserved2 != 0u)
        return failureForHeader(ChunkErrorCode::PayloadCorrupt,
                                "non-zero canonical payload reserved field", spec);
    if (std::bit_cast<std::uint32_t>(spec.cubeMin.x) != cubeX ||
        std::bit_cast<std::uint32_t>(spec.cubeMin.y) != cubeY ||
        std::bit_cast<std::uint32_t>(spec.cubeMin.z) != cubeZ ||
        std::bit_cast<std::uint32_t>(spec.cubeLength) != cubeLen)
        return failureForHeader(ChunkErrorCode::BoundsMismatch,
                                "canonical payload cube bounds differ from header",
                                spec);
    if (spec.nodeCount != static_cast<std::uint64_t>(nodeCount))
        return failureForHeader(ChunkErrorCode::SizeMismatch,
                                "header nodeCount differs from canonical payload",
                                spec);
    if (static_cast<std::uint64_t>(nodeCount) > options.maxNodeCount)
        return failureForHeader(ChunkErrorCode::NodeCountLimitExceeded,
                                "canonical node count exceeds maxNodeCount", spec);
    const std::uint64_t recordBytes =
        static_cast<std::uint64_t>(nodeCount) * ChunkNodeRecord::kSerializedBytes;
    const std::uint64_t versionBytes =
        static_cast<std::uint64_t>(nodeCount) * sizeof(std::uint32_t);
    if (recordBytes + versionBytes >
        std::numeric_limits<std::uint64_t>::max() -
            ChunkFileHeader::kOctreePreambleBytes)
        return failureForHeader(ChunkErrorCode::SizeOverflow,
                                "canonical payload size overflows", spec);
    const std::uint64_t expectedBytes =
        ChunkFileHeader::kOctreePreambleBytes + recordBytes + versionBytes;
    if (expectedBytes != static_cast<std::uint64_t>(size) ||
        expectedBytes != spec.uncompressedBytes)
        return failureForHeader(ChunkErrorCode::SizeMismatch,
                                "canonical payload length mismatch", spec);
    if (expectedBytes > options.maxUncompressedBytes)
        return failureForHeader(ChunkErrorCode::SizeLimitExceeded,
                                "canonical payload exceeds maxUncompressedBytes",
                                spec);

    ChunkSnapshot snapshot;
    snapshot.key = keyFromHeader(spec);
    snapshot.cubeMin = spec.cubeMin;
    snapshot.cubeLength = spec.cubeLength;
    snapshot.revision = spec.chunkRevision;
    snapshot.payloadKind = ChunkPayloadKind::OctreeGzip;
    snapshot.payloadVersion = 1u;
    snapshot.nodes.resize(nodeCount);
    snapshot.nodeVersions.resize(nodeCount);
    for (std::uint32_t i = 0; i < nodeCount; ++i) {
        if (cancelled(cancel))
            return failureForHeader(ChunkErrorCode::Cancelled,
                                    "canonical octree parse cancelled", spec);
        if (!decodeRecord(data, size, offset,
                          snapshot.nodes[static_cast<std::size_t>(i)]))
            return failureForHeader(ChunkErrorCode::PayloadCorrupt,
                                    "canonical node record is malformed", spec);
    }
    for (std::uint32_t& version : snapshot.nodeVersions) {
        if (!ChunkByteIo::getU32(data, size, offset, version))
            return failureForHeader(ChunkErrorCode::PayloadTruncated,
                                    "canonical version table is truncated", spec);
    }
    if (offset != size)
        return failureForHeader(ChunkErrorCode::PayloadCorrupt,
                                "trailing canonical payload bytes", spec);
    ChunkError validation = snapshot.validate();
    if (!validation.ok()) return ChunkResult::fail(validation);
    out = std::move(snapshot);
    return ChunkResult::ok();
}

ChunkResult ChunkCodec::gzipCompress(const std::uint8_t* input,
                                     std::size_t inputSize, int level,
                                     std::size_t bufferBytes,
                                     std::uint64_t maxOutputBytes,
                                     std::vector<std::uint8_t>& out,
                                     const std::atomic<bool>* cancel) {
    out.clear();
    if (level < 1 || level > 9)
        return ChunkResult::fail(ChunkErrorCode::InvalidArgument,
                                 "gzip level must be in 1..9");
    if (bufferBytes < 1024u || bufferBytes > 1024u * 1024u)
        return ChunkResult::fail(ChunkErrorCode::InvalidArgument,
                                 "gzip buffer size is out of range");
    if (input == nullptr && inputSize != 0u)
        return ChunkResult::fail(ChunkErrorCode::InvalidArgument,
                                 "null gzip input");
    z_stream stream{};
    if (deflateInit2(&stream, level, Z_DEFLATED,
                     ChunkFileHeader::kGzipWindowBits, 8,
                     Z_DEFAULT_STRATEGY) != Z_OK)
        return ChunkResult::fail(ChunkErrorCode::CompressionError,
                                 "deflateInit2 failed");
    struct EndGuard {
        z_stream& s;
        ~EndGuard() { deflateEnd(&s); }
    } guard{stream};

    std::vector<std::uint8_t> outBuffer(bufferBytes);
    std::size_t offset = 0;
    int ret = Z_OK;
    while (true) {
        if (cancelled(cancel)) {
            out.clear();
            return ChunkResult::fail(ChunkErrorCode::Cancelled,
                                     "gzip compression cancelled");
        }
        if (stream.avail_in == 0u && offset < inputSize) {
            const std::size_t remaining = inputSize - offset;
            const std::size_t chunk = std::min<std::size_t>(
                remaining, static_cast<std::size_t>(0x7FFFFFFFu));
            stream.next_in = const_cast<Bytef*>(input + offset);
            stream.avail_in = static_cast<uInt>(chunk);
            offset += chunk;
        }
        const int flush = (offset >= inputSize && stream.avail_in == 0u)
                              ? Z_FINISH
                              : Z_NO_FLUSH;
        stream.next_out = outBuffer.data();
        stream.avail_out = static_cast<uInt>(outBuffer.size());
        ret = deflate(&stream, flush);
        if (ret == Z_STREAM_ERROR || ret == Z_BUF_ERROR) {
            out.clear();
            return ChunkResult::fail(ChunkErrorCode::CompressionError,
                                     "deflate failed");
        }
        const std::size_t produced = outBuffer.size() - stream.avail_out;
        if (produced > 0u) {
            if (produced > maxOutputBytes ||
                out.size() > maxOutputBytes - produced) {
                out.clear();
                return ChunkResult::fail(
                    ChunkErrorCode::SizeLimitExceeded,
                    "compressed chunk payload exceeds maxStoredBytes");
            }
            out.insert(out.end(), outBuffer.begin(),
                       outBuffer.begin() + static_cast<std::ptrdiff_t>(produced));
        }
        if (ret == Z_STREAM_END) break;
    }
    return ChunkResult::ok();
}

ChunkResult ChunkCodec::gzipDecompress(const std::uint8_t* input,
                                       std::size_t inputSize,
                                       std::size_t bufferBytes,
                                       std::uint64_t maxOutputBytes,
                                       std::vector<std::uint8_t>& out,
                                       const std::atomic<bool>* cancel) {
    out.clear();
    if (bufferBytes < 1024u || bufferBytes > 1024u * 1024u)
        return ChunkResult::fail(ChunkErrorCode::InvalidArgument,
                                 "gzip buffer size is out of range");
    if (input == nullptr || inputSize == 0u)
        return ChunkResult::fail(ChunkErrorCode::PayloadTruncated,
                                 "empty gzip payload");
    z_stream stream{};
    if (inflateInit2(&stream, ChunkFileHeader::kGzipWindowBits) != Z_OK)
        return ChunkResult::fail(ChunkErrorCode::DecompressionError,
                                 "inflateInit2 failed");
    struct EndGuard {
        z_stream& s;
        ~EndGuard() { inflateEnd(&s); }
    } guard{stream};

    std::vector<std::uint8_t> outBuffer(bufferBytes);
    std::size_t offset = 0;
    bool streamEnded = false;
    while (!streamEnded) {
        if (cancelled(cancel)) {
            out.clear();
            return ChunkResult::fail(ChunkErrorCode::Cancelled,
                                     "gzip decompression cancelled");
        }
        if (stream.avail_in == 0u && offset < inputSize) {
            const std::size_t remaining = inputSize - offset;
            const std::size_t chunk = std::min<std::size_t>(
                remaining, static_cast<std::size_t>(0x7FFFFFFFu));
            stream.next_in = const_cast<Bytef*>(input + offset);
            stream.avail_in = static_cast<uInt>(chunk);
            offset += chunk;
        }
        stream.next_out = outBuffer.data();
        stream.avail_out = static_cast<uInt>(outBuffer.size());
        const int ret = inflate(&stream, Z_NO_FLUSH);
        if (ret == Z_STREAM_END) {
            streamEnded = true;
        } else if (ret != Z_OK) {
            out.clear();
            return ChunkResult::fail(ChunkErrorCode::DecompressionError,
                                     "inflate failed or truncated gzip stream");
        }
        const std::size_t produced = outBuffer.size() - stream.avail_out;
        if (produced > 0u) {
            if (produced > maxOutputBytes ||
                out.size() > maxOutputBytes - produced) {
                out.clear();
                return ChunkResult::fail(
                    ChunkErrorCode::SizeLimitExceeded,
                    "decompressed chunk payload exceeds declared/configured cap");
            }
            out.insert(out.end(), outBuffer.begin(),
                       outBuffer.begin() + static_cast<std::ptrdiff_t>(produced));
        }
        if (!streamEnded && stream.avail_in == 0u && offset >= inputSize &&
            produced == 0u) {
            out.clear();
            return ChunkResult::fail(ChunkErrorCode::PayloadTruncated,
                                     "truncated gzip stream before end marker");
        }
    }
    if (stream.avail_in != 0u || offset < inputSize) {
        out.clear();
        return ChunkResult::fail(ChunkErrorCode::PayloadCorrupt,
                                 "trailing bytes after gzip stream");
    }
    return ChunkResult::ok();
}

ChunkResult ChunkCodec::encode(const ChunkSnapshot& snapshot,
                               const ChunkCodecOptions& options,
                               ChunkEncodedPayload& out,
                               const std::atomic<bool>* cancel) {
    ChunkError optionError = options.validate();
    if (!optionError.ok()) return ChunkResult::fail(optionError);
    ChunkError validation = snapshot.validate();
    if (!validation.ok()) return ChunkResult::fail(validation);
    if (snapshot.estimatedBytes() > options.maxSnapshotBytes)
        return failed(ChunkErrorCode::SizeLimitExceeded,
                      "snapshot exceeds configured maxSnapshotBytes", snapshot);

    ChunkEncodedPayload encoded;
    encoded.payloadKind = snapshot.payloadKind;
    encoded.payloadVersion = snapshot.payloadVersion;
    if (snapshot.payloadKind == ChunkPayloadKind::OctreeGzip) {
        std::vector<std::uint8_t> canonical;
        ChunkResult serialize = serializeCanonicalOctree(snapshot, options,
                                                         canonical, cancel);
        if (!serialize.success) {
            ChunkError error = serialize.error;
            if (error.key == ChunkKey{}) error.key = snapshot.key;
            if (error.revision == 0u) error.revision = snapshot.revision;
            return ChunkResult::fail(error);
        }
        encoded.codec = ChunkCodecId::Gzip;
        encoded.codecFlags =
            (static_cast<std::uint32_t>(ChunkFileHeader::kGzipWindowBits) << 8u) |
            static_cast<std::uint32_t>(options.gzipLevel);
        encoded.nodeCount = snapshot.nodes.size();
        encoded.uncompressedBytes = canonical.size();
        encoded.hasNodeVersions = true;
        ChunkResult compress = gzipCompress(
            canonical.data(), canonical.size(), options.gzipLevel,
            options.gzipBufferBytes, options.maxStoredBytes,
            encoded.storedBytes, cancel);
        if (!compress.success) {
            ChunkError error = compress.error;
            error.key = snapshot.key;
            error.revision = snapshot.revision;
            return ChunkResult::fail(error);
        }
    } else if (snapshot.payloadKind == ChunkPayloadKind::SdfCmp01Native) {
        if (snapshot.nativeBytes.size() > options.maxStoredBytes ||
            snapshot.nativeBytes.size() > options.maxUncompressedBytes)
            return failed(ChunkErrorCode::SizeLimitExceeded,
                          "native SDFCMP01 payload exceeds configured caps",
                          snapshot);
        encoded.codec = ChunkCodecId::None;
        encoded.codecFlags = 0u;
        encoded.nodeCount = 0u;
        encoded.uncompressedBytes = snapshot.nativeBytes.size();
        encoded.hasNodeVersions = false;
        encoded.storedBytes = snapshot.nativeBytes;
    } else {
        return failed(ChunkErrorCode::UnsupportedPayloadKind,
                      "unsupported snapshot payload kind", snapshot);
    }
    encoded.payloadCrc32 = ChunkChecksum::crc32(encoded.storedBytes.data(),
                                                encoded.storedBytes.size());
    out = std::move(encoded);
    return ChunkResult::ok();
}

ChunkResult ChunkCodec::decode(const ChunkFileHeader& header,
                               const std::uint8_t* storedPayload,
                               std::size_t storedSize,
                               const ChunkCodecOptions& options,
                               ChunkSnapshot& out,
                               const std::atomic<bool>* cancel) {
    ChunkError optionError = options.validate();
    if (!optionError.ok()) return ChunkResult::fail(optionError);
    const ChunkFileHeader::Spec& spec = header.spec();
    if (storedSize == 0u && spec.storedBytes != 0u)
        return failureForHeader(ChunkErrorCode::PayloadTruncated,
                                "missing stored chunk payload", spec);
    if (spec.payloadKind == ChunkPayloadKind::OctreeGzip &&
        spec.flags != ChunkFileHeader::kFlagHasNodeVersions)
        return failureForHeader(ChunkErrorCode::UnsupportedFlags,
                                "OCTREE_GZIP requires node version table", spec);
    if (storedSize != spec.storedBytes)
        return failureForHeader(ChunkErrorCode::SizeMismatch,
                                "stored payload size differs from header", spec);
    if (spec.storedBytes > options.maxStoredBytes)
        return failureForHeader(ChunkErrorCode::SizeLimitExceeded,
                                "stored payload exceeds maxStoredBytes", spec);
    if (spec.uncompressedBytes > options.maxUncompressedBytes)
        return failureForHeader(ChunkErrorCode::SizeLimitExceeded,
                                "declared payload exceeds maxUncompressedBytes",
                                spec);
    if (spec.nodeCount > options.maxNodeCount)
        return failureForHeader(ChunkErrorCode::NodeCountLimitExceeded,
                                "declared node count exceeds maxNodeCount", spec);
    if (storedPayload == nullptr && storedSize != 0u)
        return failureForHeader(ChunkErrorCode::PayloadTruncated,
                                "null stored payload pointer", spec);
    const std::uint32_t actualCrc =
        ChunkChecksum::crc32(storedPayload, storedSize);
    if (actualCrc != spec.payloadCrc32)
        return failureForHeader(ChunkErrorCode::PayloadChecksumMismatch,
                                "stored payload CRC32 mismatch", spec);

    if (spec.payloadKind == ChunkPayloadKind::OctreeGzip) {
        if (spec.codec != ChunkCodecId::Gzip)
            return failureForHeader(ChunkErrorCode::UnsupportedCodec,
                                    "OCTREE_GZIP requires gzip codec", spec);
        if (spec.nodeCount > options.maxNodeCount)
            return failureForHeader(ChunkErrorCode::NodeCountLimitExceeded,
                                    "node count exceeds maxNodeCount", spec);
        std::vector<std::uint8_t> canonical;
        const std::uint64_t cap = std::min<std::uint64_t>(
            spec.uncompressedBytes, options.maxUncompressedBytes);
        ChunkResult inflate = gzipDecompress(
            storedPayload, storedSize, options.gzipBufferBytes, cap, canonical,
            cancel);
        if (!inflate.success) {
            ChunkError error = inflate.error;
            error.key = keyFromHeader(spec);
            error.revision = spec.chunkRevision;
            return ChunkResult::fail(error);
        }
        if (canonical.size() != spec.uncompressedBytes)
            return failureForHeader(ChunkErrorCode::SizeMismatch,
                                    "inflated payload size differs from header",
                                    spec);
        return parseCanonicalOctree(canonical.data(), canonical.size(), header,
                                    options, out, cancel);
    }
    if (spec.payloadKind == ChunkPayloadKind::SdfCmp01Native) {
        if (spec.codec != ChunkCodecId::None || spec.codecFlags != 0u ||
            spec.flags != 0u)
            return failureForHeader(ChunkErrorCode::UnsupportedFlags,
                                    "SDFCMP01_NATIVE header flags/codec invalid",
                                    spec);
        if (spec.storedBytes != spec.uncompressedBytes)
            return failureForHeader(ChunkErrorCode::SizeMismatch,
                                    "native payload sizes differ", spec);
        if (storedSize > options.maxSnapshotBytes)
            return failureForHeader(ChunkErrorCode::SizeLimitExceeded,
                                    "native document exceeds maxSnapshotBytes",
                                    spec);
        if (storedSize < 12u)
            return failureForHeader(ChunkErrorCode::PayloadTruncated,
                                    "native SDFCMP01 document is truncated", spec);
        if (std::memcmp(storedPayload, "SDFCMP01", 8) != 0)
            return failureForHeader(ChunkErrorCode::PayloadCorrupt,
                                    "native payload lacks SDFCMP01 magic", spec);
        const std::uint32_t innerVersion =
            ChunkByteIo::decodeU32(storedPayload + 8);
        if (innerVersion < 1u ||
            innerVersion > SdfCompressedSerializer::kVersion)
            return failureForHeader(ChunkErrorCode::UnsupportedPayloadVersion,
                                    "native SDFCMP01 version is unsupported",
                                    spec);
        if (innerVersion != spec.payloadVersion)
            return failureForHeader(ChunkErrorCode::SizeMismatch,
                                    "header payloadVersion differs from native version",
                                    spec);
        ChunkSnapshot snapshot;
        snapshot.key = keyFromHeader(spec);
        snapshot.cubeMin = spec.cubeMin;
        snapshot.cubeLength = spec.cubeLength;
        snapshot.revision = spec.chunkRevision;
        snapshot.payloadKind = ChunkPayloadKind::SdfCmp01Native;
        snapshot.payloadVersion = innerVersion;
        snapshot.nativeBytes.assign(storedPayload, storedPayload + storedSize);
        ChunkError validation = snapshot.validate();
        if (!validation.ok()) return ChunkResult::fail(validation);
        out = std::move(snapshot);
        return ChunkResult::ok();
    }
    return failureForHeader(ChunkErrorCode::UnsupportedPayloadKind,
                            "unsupported payload kind", spec);
}
