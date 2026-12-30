#include "src/geometry/octree/residency/ChunkSnapshot.hpp"

#include <cmath>
#include <cstring>
#include <limits>
#include <string>

#include "src/geometry/octree/compression/SdfCompressedSerializer.hpp"
#include "src/geometry/octree/residency/detail/ChunkByteIo.hpp"

namespace {

bool finiteVec3(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

ChunkError validateOctreeTopology(const ChunkSnapshot& snapshot) {
    const std::size_t count = snapshot.nodes.size();
    if (count > static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max()))
        return ChunkError::failure(ChunkErrorCode::SizeLimitExceeded,
                                   "snapshot node count exceeds uint32 range",
                                   snapshot.key, snapshot.revision);
    if (snapshot.nodeVersions.size() != count)
        return ChunkError::failure(
            ChunkErrorCode::InvalidSnapshot,
            "node version table is not aligned with node records",
            snapshot.key, snapshot.revision);
    if (count == 0) return ChunkError::success();

    // The canonical layout is deterministic pre-order: root is record 0 and
    // each present child must be the next not-yet-visited record. This rejects
    // out-of-range references, duplicate parents, unreachable nodes and cycles
    // in one bounded iterative pass.
    std::uint32_t expectedNext = 1;
    struct Frame {
        std::uint32_t index = 0;
        std::uint8_t nextSlot = 0;
    };
    std::vector<Frame> stack;
    stack.push_back(Frame{0, 0});
    while (!stack.empty()) {
        Frame& frame = stack.back();
        if (frame.nextSlot >= 8) {
            stack.pop_back();
            continue;
        }
        const std::uint8_t slot = frame.nextSlot++;
        const std::uint32_t child = snapshot.nodes[frame.index].children[slot];
        if (child == ChunkNodeRecord::kNoChild) continue;
        if (child != expectedNext || child >= count) {
            return ChunkError::failure(
                ChunkErrorCode::InvalidTopology,
                "child reference breaks deterministic pre-order/local range",
                snapshot.key, snapshot.revision);
        }
        ++expectedNext;
        if (stack.size() > count) {
            return ChunkError::failure(ChunkErrorCode::InvalidTopology,
                                       "snapshot topology exceeds node count",
                                       snapshot.key, snapshot.revision);
        }
        stack.push_back(Frame{child, 0});
    }
    if (expectedNext != count) {
        return ChunkError::failure(
            ChunkErrorCode::InvalidTopology,
            "snapshot contains unreachable or duplicate local records",
            snapshot.key, snapshot.revision);
    }
    return ChunkError::success();
}

} // namespace

std::uint64_t ChunkSnapshot::estimatedBytes() const {
    return sizeof(ChunkSnapshot) +
           static_cast<std::uint64_t>(nodes.size()) * sizeof(ChunkNodeRecord) +
           static_cast<std::uint64_t>(nodeVersions.size()) * sizeof(std::uint32_t) +
           static_cast<std::uint64_t>(nativeBytes.size());
}

ChunkError ChunkSnapshot::validate() const {
    if (!finiteVec3(cubeMin) || !std::isfinite(cubeLength) || cubeLength <= 0.0f) {
        return ChunkError::failure(ChunkErrorCode::BoundsMismatch,
                                   "snapshot cube bounds are not finite/positive",
                                   key, revision);
    }
    if (payloadKind == ChunkPayloadKind::OctreeGzip) {
        if (payloadVersion != 1u) {
            return ChunkError::failure(
                ChunkErrorCode::UnsupportedPayloadVersion,
                "OCTREE_GZIP snapshot requires payload version 1", key,
                revision);
        }
        if (!nativeBytes.empty()) {
            return ChunkError::failure(
                ChunkErrorCode::InvalidSnapshot,
                "OCTREE_GZIP snapshot must not carry native SDFCMP bytes", key,
                revision);
        }
        return validateOctreeTopology(*this);
    }
    if (payloadKind == ChunkPayloadKind::SdfCmp01Native) {
        if (!nodes.empty() || !nodeVersions.empty()) {
            return ChunkError::failure(
                ChunkErrorCode::InvalidSnapshot,
                "SDFCMP01_NATIVE snapshot must not carry octree records", key,
                revision);
        }
        if (nativeBytes.size() < 12u) {
            return ChunkError::failure(ChunkErrorCode::PayloadTruncated,
                                       "native SDFCMP01 document is truncated",
                                       key, revision);
        }
        if (std::memcmp(nativeBytes.data(), SdfCompressedSerializer::magic(),
                        8) != 0) {
            return ChunkError::failure(ChunkErrorCode::PayloadCorrupt,
                                       "native payload does not start with SDFCMP01",
                                       key, revision);
        }
        const std::uint32_t version =
            ChunkByteIo::decodeU32(nativeBytes.data() + 8);
        if (version < 1u || version > SdfCompressedSerializer::kVersion) {
            return ChunkError::failure(
                ChunkErrorCode::UnsupportedPayloadVersion,
                "native SDFCMP01 document version is unsupported", key,
                revision);
        }
        if (payloadVersion != version) {
            return ChunkError::failure(
                ChunkErrorCode::PayloadCorrupt,
                "native payload version does not match snapshot version", key,
                revision);
        }
        SdfCompressedOctree decoded;
        std::string error;
        if (!SdfCompressedSerializer::deserialize(
                nativeBytes.data(), nativeBytes.size(), decoded, &error)) {
            return ChunkError::failure(
                ChunkErrorCode::PayloadCorrupt,
                "native SDFCMP01 validation failed: " + error, key, revision);
        }
        return ChunkError::success();
    }
    return ChunkError::failure(ChunkErrorCode::UnsupportedPayloadKind,
                               "unknown snapshot payload kind", key, revision);
}

ChunkResult ChunkSnapshot::createEmpty(const ChunkKey& key,
                                       const glm::vec3& cubeMin,
                                       float cubeLength,
                                       std::uint64_t revision,
                                       ChunkSnapshot& out) {
    ChunkSnapshot snapshot;
    snapshot.key = key;
    snapshot.cubeMin = cubeMin;
    snapshot.cubeLength = cubeLength;
    snapshot.revision = revision;
    snapshot.payloadKind = ChunkPayloadKind::OctreeGzip;
    snapshot.payloadVersion = 1;
    ChunkError error = snapshot.validate();
    if (!error.ok()) return ChunkResult::fail(error);
    out = std::move(snapshot);
    return ChunkResult::ok();
}

ChunkResult ChunkSnapshot::createNative(
    const ChunkKey& key, const glm::vec3& cubeMin, float cubeLength,
    std::uint64_t revision, const std::vector<std::uint8_t>& bytes,
    ChunkSnapshot& out) {
    ChunkSnapshot snapshot;
    snapshot.key = key;
    snapshot.cubeMin = cubeMin;
    snapshot.cubeLength = cubeLength;
    snapshot.revision = revision;
    snapshot.payloadKind = ChunkPayloadKind::SdfCmp01Native;
    if (bytes.size() < 12u) {
        return ChunkResult::fail(
            ChunkError::failure(ChunkErrorCode::PayloadTruncated,
                                "native SDFCMP01 document is truncated", key,
                                revision));
    }
    snapshot.payloadVersion = ChunkByteIo::decodeU32(bytes.data() + 8);
    snapshot.nativeBytes = bytes;
    ChunkError error = snapshot.validate();
    if (!error.ok()) return ChunkResult::fail(error);
    out = std::move(snapshot);
    return ChunkResult::ok();
}
