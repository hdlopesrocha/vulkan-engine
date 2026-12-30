#include "src/geometry/octree/residency/ChunkSnapshotBuilder.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#include <limits>
#include <shared_mutex>
#include <string>
#include <unordered_set>
#include <vector>

#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeAllocator.hpp"
#include "src/geometry/octree/OctreeNode.hpp"

namespace {

bool cancelled(const std::atomic<bool>* cancel) {
    return cancel != nullptr && cancel->load(std::memory_order_relaxed);
}

std::uint32_t floatBits(float value) {
    return std::bit_cast<std::uint32_t>(value);
}

std::uint32_t vecBits(float value) {
    return std::bit_cast<std::uint32_t>(value);
}

// Resolves the octree node whose cube is the target chunk cell. Traversal
// follows the existing BoundingCube octant split from the current tree root;
// the manifest lattice is world-space stable, so root expansion still reaches
// the same cell as long as the root cube contains/aligned to it.
ChunkResult resolveChunkRoot(const Octree& tree, const ChunkKey& key,
                             const glm::vec3& targetMin, float targetLength,
                             OctreeNode*& outNode, std::string& failure) {
    if (tree.root == nullptr || tree.allocator == nullptr) {
        failure = "octree has no root/allocator";
        return ChunkResult::fail(ChunkErrorCode::ChunkNotFound, failure, key);
    }
    const float rootLength = tree.getLengthX();
    if (!std::isfinite(rootLength) || rootLength <= 0.0f) {
        failure = "octree root cube has invalid length";
        return ChunkResult::fail(ChunkErrorCode::BoundsMismatch, failure, key);
    }
    const glm::vec3 rootMin = tree.getMin();
    const float eps = 1e-5f * std::max(1.0f, targetLength);
    // Target cube must lie inside the root cube (with small float tolerance).
    if (targetMin.x < rootMin.x - eps || targetMin.y < rootMin.y - eps ||
        targetMin.z < rootMin.z - eps ||
        targetMin.x + targetLength > rootMin.x + rootLength + eps ||
        targetMin.y + targetLength > rootMin.y + rootLength + eps ||
        targetMin.z + targetLength > rootMin.z + rootLength + eps) {
        failure = "chunk cube is outside the octree root cube";
        return ChunkResult::fail(ChunkErrorCode::BoundsMismatch, failure, key);
    }
    BoundingCube current(rootMin, rootLength);
    OctreeNode* node = tree.root;
    for (int depth = 0; current.getLengthX() > targetLength + eps; ++depth) {
        if (depth > 64) {
            failure = "octree chunk resolution exceeded depth guard";
            return ChunkResult::fail(ChunkErrorCode::InvalidTopology, failure,
                                     key);
        }
        const float half = current.getLengthX() * 0.5f;
        const glm::vec3 currentMin = current.getMin();
        const float targetCenterX = targetMin.x + targetLength * 0.5f;
        const float targetCenterY = targetMin.y + targetLength * 0.5f;
        const float targetCenterZ = targetMin.z + targetLength * 0.5f;
        const int slot =
            (targetCenterX >= currentMin.x + half ? 4 : 0) +
            (targetCenterY >= currentMin.y + half ? 2 : 0) +
            (targetCenterZ >= currentMin.z + half ? 1 : 0);
        const BoundingCube child = current.getChild(slot);
        const glm::vec3 childMin = child.getMin();
        const float childEdge = child.getLengthX();
        if (targetMin.x < childMin.x - eps || targetMin.y < childMin.y - eps ||
            targetMin.z < childMin.z - eps ||
            targetMin.x + targetLength > childMin.x + childEdge + eps ||
            targetMin.y + targetLength > childMin.y + childEdge + eps ||
            targetMin.z + targetLength > childMin.z + childEdge + eps) {
            failure = "chunk cube is not aligned to octree octants";
            return ChunkResult::fail(ChunkErrorCode::BoundsMismatch, failure,
                                     key);
        }
        OctreeNode* children[8] = {nullptr, nullptr, nullptr, nullptr,
                                   nullptr, nullptr, nullptr, nullptr};
        node->getChildren(*tree.allocator, children);
        node = children[slot];
        if (node == nullptr) {
            failure = "chunk subtree root is absent from the live octree";
            return ChunkResult::fail(ChunkErrorCode::ChunkNotFound, failure,
                                     key);
        }
        current = child;
    }
    if (std::fabs(current.getLengthX() - targetLength) > eps) {
        failure = "chunk cube length is not an octree-aligned subdivision";
        return ChunkResult::fail(ChunkErrorCode::BoundsMismatch, failure, key);
    }
    const glm::vec3 currentMin = current.getMin();
    if (std::fabs(currentMin.x - targetMin.x) > eps ||
        std::fabs(currentMin.y - targetMin.y) > eps ||
        std::fabs(currentMin.z - targetMin.z) > eps) {
        failure = "chunk cube minimum does not match the octree cell";
        return ChunkResult::fail(ChunkErrorCode::BoundsMismatch, failure, key);
    }
    // Anchor the target cell to existing octree chunk semantics: level 0 is a
    // chunk node directly; deeper dyadic levels must trace back to a chunk node
    // by doubling the edge chunkLevel times.
    float anchorEdge = targetLength;
    for (std::uint32_t i = 0; i < key.chunkLevel; ++i) {
        anchorEdge *= 2.0f;
        if (!std::isfinite(anchorEdge)) {
            failure = "chunk hierarchy level overflows chunk edge";
            return ChunkResult::fail(ChunkErrorCode::BoundsMismatch, failure,
                                     key);
        }
    }
    if (!tree.isChunkNode(anchorEdge)) {
        failure = "target cell does not match Octree::isChunkNode semantics";
        return ChunkResult::fail(ChunkErrorCode::BoundsMismatch, failure, key);
    }
    outNode = node;
    return ChunkResult::ok();
}

ChunkNodeRecord captureRecord(const OctreeNode& node) {
    ChunkNodeRecord record;
    float sdf[8] = {};
    node.copySdf(sdf);
    for (int i = 0; i < 8; ++i)
        record.sdfBits[static_cast<std::size_t>(i)] = floatBits(sdf[i]);
    record.brushIndex = node.getBrush();
    record.textureType = node.getTextureType();
    const glm::vec2 data = node.getData();
    record.dataBits[0] = vecBits(data.x);
    record.dataBits[1] = vecBits(data.y);
    const glm::vec3 hsv = node.getHSV();
    record.hsvBits[0] = vecBits(hsv.x);
    record.hsvBits[1] = vecBits(hsv.y);
    record.hsvBits[2] = vecBits(hsv.z);
    record.bits = node.bits;
    record.lod = node.getLod();
    record.chunkLod = node.getChunkLod();
    return record;
}

} // namespace

ChunkResult ChunkSnapshotBuilder::captureOctree(
    const Octree& tree, const ChunkKey& key, const glm::vec3& cubeMin,
    float cubeLength, std::uint64_t revision,
    const ChunkCodecOptions& options, ChunkSnapshot& out,
    std::uint64_t* outLockHoldNanoseconds, const std::atomic<bool>* cancel) {
    if (outLockHoldNanoseconds != nullptr) *outLockHoldNanoseconds = 0;
    ChunkError optionError = options.validate();
    if (!optionError.ok()) return ChunkResult::fail(optionError);
    if (!std::isfinite(cubeMin.x) || !std::isfinite(cubeMin.y) ||
        !std::isfinite(cubeMin.z) || !std::isfinite(cubeLength) ||
        cubeLength <= 0.0f)
        return ChunkResult::fail(ChunkErrorCode::BoundsMismatch,
                                 "requested chunk cube is invalid", key,
                                 revision);
    if (cancelled(cancel))
        return ChunkResult::fail(ChunkErrorCode::Cancelled,
                                 "snapshot capture cancelled", key, revision);

    ChunkSnapshot snapshot;
    snapshot.key = key;
    snapshot.cubeMin = cubeMin;
    snapshot.cubeLength = cubeLength;
    snapshot.revision = revision;
    snapshot.payloadKind = ChunkPayloadKind::OctreeGzip;
    snapshot.payloadVersion = 1u;

    std::uint64_t holdNs = 0;
    ChunkResult result = ChunkResult::ok();
    {
        std::shared_lock<std::shared_mutex> lock(tree.treeMutex);
        const auto holdStart = std::chrono::steady_clock::now();
        OctreeNode* rootNode = nullptr;
        std::string failure;
        result = resolveChunkRoot(tree, key, cubeMin, cubeLength, rootNode,
                                  failure);
        if (result.success) {
            if (cancelled(cancel)) {
                result = ChunkResult::fail(ChunkErrorCode::Cancelled,
                                           "snapshot capture cancelled", key,
                                           revision);
            }
        }
        if (result.success) {
            const std::uint64_t perNodeBytes =
                sizeof(ChunkNodeRecord) + sizeof(std::uint32_t);
            const auto withinCaps = [&](std::size_t count) -> bool {
                return static_cast<std::uint64_t>(count) <= options.maxNodeCount &&
                       sizeof(ChunkSnapshot) +
                               static_cast<std::uint64_t>(count) * perNodeBytes <=
                           options.maxSnapshotBytes;
            };
            if (!withinCaps(1u)) {
                result = ChunkResult::fail(
                    ChunkErrorCode::SizeLimitExceeded,
                    "chunk snapshot exceeds configured node/snapshot cap", key,
                    revision);
            }
            if (result.success) {
                std::unordered_set<const OctreeNode*> seen;
                seen.insert(rootNode);
                struct Frame {
                    OctreeNode* node = nullptr;
                    std::uint32_t recordIndex = 0;
                    std::uint8_t nextSlot = 0;
                    std::array<OctreeNode*, 8> children{};
                };
                const auto fillChildren = [&](Frame& frame) {
                    for (OctreeNode*& child : frame.children) child = nullptr;
                    frame.node->getChildren(*tree.allocator, frame.children.data());
                };
                snapshot.nodes.push_back(captureRecord(*rootNode));
                snapshot.nodeVersions.push_back(rootNode->version);
                std::vector<Frame> stack;
                stack.reserve(64);
                Frame rootFrame;
                rootFrame.node = rootNode;
                rootFrame.recordIndex = 0;
                rootFrame.nextSlot = 0;
                fillChildren(rootFrame);
                stack.push_back(rootFrame);
                while (!stack.empty() && result.success) {
                    if (cancelled(cancel)) {
                        result = ChunkResult::fail(
                            ChunkErrorCode::Cancelled,
                            "snapshot capture cancelled", key, revision);
                        break;
                    }
                    Frame& top = stack.back();
                    if (top.nextSlot >= 8u) {
                        stack.pop_back();
                        continue;
                    }
                    const std::uint32_t slot = top.nextSlot++;
                    OctreeNode* child = top.children[slot];
                    if (child == nullptr) continue;
                    const std::uint32_t parentIndex = top.recordIndex;
                    if (seen.find(child) != seen.end()) {
                        result = ChunkResult::fail(
                            ChunkErrorCode::InvalidTopology,
                            "octree chunk contains a cycle or shared child", key,
                            revision);
                        break;
                    }
                    if (!withinCaps(snapshot.nodes.size() + 1u)) {
                        result = ChunkResult::fail(
                            ChunkErrorCode::SizeLimitExceeded,
                            "chunk snapshot exceeds configured node/snapshot cap",
                            key, revision);
                        break;
                    }
                    seen.insert(child);
                    const std::uint32_t newIndex =
                        static_cast<std::uint32_t>(snapshot.nodes.size());
                    snapshot.nodes[parentIndex].children[slot] = newIndex;
                    snapshot.nodes.push_back(captureRecord(*child));
                    snapshot.nodeVersions.push_back(child->version);
                    Frame childFrame;
                    childFrame.node = child;
                    childFrame.recordIndex = newIndex;
                    childFrame.nextSlot = 0;
                    fillChildren(childFrame);
                    stack.push_back(childFrame);
                }
            }
        }
        const auto holdEnd = std::chrono::steady_clock::now();
        holdNs = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(holdEnd -
                                                                 holdStart)
                .count());
    }
    if (outLockHoldNanoseconds != nullptr) *outLockHoldNanoseconds = holdNs;
    if (!result.success) return result;
    ChunkError validation = snapshot.validate();
    if (!validation.ok()) return ChunkResult::fail(validation);
    if (snapshot.estimatedBytes() > options.maxSnapshotBytes)
        return ChunkResult::fail(ChunkErrorCode::SizeLimitExceeded,
                                 "chunk snapshot exceeds maxSnapshotBytes", key,
                                 revision);
    out = std::move(snapshot);
    return ChunkResult::ok();
}

ChunkResult ChunkSnapshotBuilder::snapshotFromSource(
    const ChunkSource& source, std::uint64_t revision,
    const ChunkCodecOptions& options, ChunkSnapshot& out,
    std::uint64_t* outLockHoldNanoseconds, const std::atomic<bool>* cancel) {
    if (outLockHoldNanoseconds != nullptr) *outLockHoldNanoseconds = 0;
    if (!source.valid())
        return ChunkResult::fail(ChunkErrorCode::InvalidArgument,
                                 "chunk source is invalid",
                                 source.chunkKey(), revision);
    if (cancelled(cancel))
        return ChunkResult::fail(ChunkErrorCode::Cancelled,
                                 "snapshot capture cancelled", source.chunkKey(),
                                 revision);
    if (source.kind() == ChunkSource::Kind::Octree) {
        if (!source.tree())
            return ChunkResult::fail(ChunkErrorCode::InvalidArgument,
                                     "octree source has no tree",
                                     source.chunkKey(), revision);
        return captureOctree(*source.tree(), source.chunkKey(),
                             source.cubeMin(), source.cubeLength(), revision,
                             options, out, outLockHoldNanoseconds, cancel);
    }
    if (source.kind() == ChunkSource::Kind::NativeSdfCmp01) {
        if (!source.nativeBytes())
            return ChunkResult::fail(ChunkErrorCode::InvalidArgument,
                                     "native source has no bytes",
                                     source.chunkKey(), revision);
        const std::vector<std::uint8_t>& bytes = *source.nativeBytes();
        if (bytes.size() > options.maxSnapshotBytes ||
            bytes.size() > options.maxStoredBytes ||
            bytes.size() > options.maxUncompressedBytes)
            return ChunkResult::fail(ChunkErrorCode::SizeLimitExceeded,
                                     "native SDFCMP01 source exceeds configured caps",
                                     source.chunkKey(), revision);
        return ChunkSnapshot::createNative(
            source.chunkKey(), source.cubeMin(), source.cubeLength(), revision,
            bytes, out);
    }
    if (source.kind() == ChunkSource::Kind::Snapshot) {
        if (!source.snapshot())
            return ChunkResult::fail(ChunkErrorCode::InvalidArgument,
                                     "snapshot source has no snapshot",
                                     source.chunkKey(), revision);
        const ChunkSnapshot& stored = *source.snapshot();
        if (!(stored.key == source.chunkKey()) ||
            stored.cubeMin != source.cubeMin() ||
            stored.cubeLength != source.cubeLength())
            return ChunkResult::fail(
                ChunkErrorCode::BoundsMismatch,
                "snapshot source key/bounds differ from registration",
                source.chunkKey(), revision);
        ChunkSnapshot copy = stored;
        copy.key = source.chunkKey();
        copy.cubeMin = source.cubeMin();
        copy.cubeLength = source.cubeLength();
        copy.revision = revision;
        ChunkError validation = copy.validate();
        if (!validation.ok()) return ChunkResult::fail(validation);
        if (copy.estimatedBytes() > options.maxSnapshotBytes)
            return ChunkResult::fail(ChunkErrorCode::SizeLimitExceeded,
                                     "snapshot source exceeds maxSnapshotBytes",
                                     source.chunkKey(), revision);
        out = std::move(copy);
        return ChunkResult::ok();
    }
    return ChunkResult::fail(ChunkErrorCode::UnsupportedOperation,
                             "unsupported source kind", source.chunkKey(),
                             revision);
}
