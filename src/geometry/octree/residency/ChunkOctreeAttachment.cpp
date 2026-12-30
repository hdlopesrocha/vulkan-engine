#include "src/geometry/octree/residency/ChunkOctreeAttachment.hpp"

#include <bit>
#include <cmath>
#include <exception>
#include <memory>
#include <shared_mutex>
#include <unordered_set>
#include <vector>

#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeAllocator.hpp"
#include "src/geometry/octree/OctreeNode.hpp"
#include "src/geometry/octree/OctreeNodePayload.hpp"

namespace {

struct Path {
    OctreeNode* node = nullptr;
    OctreeNode* parent = nullptr;
    std::uint8_t parentSlot = 0;
    BoundingCube cube{glm::vec3(0.0f), 1.0f};
    bool isRoot = false;
};

ChunkResult resolvePath(Octree& tree, const ChunkKey& key,
                        const glm::vec3& targetMin, float targetLength,
                        bool allowAbsentTarget, Path& out) {
    if (tree.root == nullptr || tree.allocator == nullptr) {
        return ChunkResult::fail(ChunkErrorCode::ChunkNotFound,
                                 "octree has no root or allocator", key);
    }
    const float rootLength = tree.getLengthX();
    if (!std::isfinite(rootLength) || rootLength <= 0.0f) {
        return ChunkResult::fail(ChunkErrorCode::BoundsMismatch,
                                 "octree root cube length is invalid", key);
    }
    if (!std::isfinite(targetLength) || targetLength <= 0.0f ||
        !std::isfinite(targetMin.x) || !std::isfinite(targetMin.y) ||
        !std::isfinite(targetMin.z)) {
        return ChunkResult::fail(ChunkErrorCode::BoundsMismatch,
                                 "chunk target bounds are invalid", key);
    }
    const glm::vec3 rootMin = tree.getMin();
    const float eps = 1e-5f * std::max(1.0f, targetLength);
    if (targetMin.x < rootMin.x - eps || targetMin.y < rootMin.y - eps ||
        targetMin.z < rootMin.z - eps ||
        targetMin.x + targetLength > rootMin.x + rootLength + eps ||
        targetMin.y + targetLength > rootMin.y + rootLength + eps ||
        targetMin.z + targetLength > rootMin.z + rootLength + eps) {
        return ChunkResult::fail(ChunkErrorCode::BoundsMismatch,
                                 "chunk cube is outside the octree root", key);
    }
    BoundingCube current(rootMin, rootLength);
    OctreeNode* node = tree.root;
    OctreeNode* parent = nullptr;
    std::uint8_t parentSlot = 0;
    int depth = 0;
    while (current.getLengthX() > targetLength + eps) {
        if (++depth > 64) {
            return ChunkResult::fail(ChunkErrorCode::InvalidTopology,
                                     "chunk resolution depth guard exceeded",
                                     key);
        }
        const float half = current.getLengthX() * 0.5f;
        const glm::vec3 currentMin = current.getMin();
        const glm::vec3 targetCenter = targetMin +
                                       glm::vec3(targetLength * 0.5f);
        const int slot =
            (targetCenter.x >= currentMin.x + half ? 4 : 0) +
            (targetCenter.y >= currentMin.y + half ? 2 : 0) +
            (targetCenter.z >= currentMin.z + half ? 1 : 0);
        const BoundingCube child = current.getChild(slot);
        const glm::vec3 childMin = child.getMin();
        const float childEdge = child.getLengthX();
        if (targetMin.x < childMin.x - eps ||
            targetMin.y < childMin.y - eps ||
            targetMin.z < childMin.z - eps ||
            targetMin.x + targetLength > childMin.x + childEdge + eps ||
            targetMin.y + targetLength > childMin.y + childEdge + eps ||
            targetMin.z + targetLength > childMin.z + childEdge + eps) {
            return ChunkResult::fail(ChunkErrorCode::BoundsMismatch,
                                     "chunk cube is not aligned to octants",
                                     key);
        }
        OctreeNode* children[8] = {nullptr, nullptr, nullptr, nullptr,
                                   nullptr, nullptr, nullptr, nullptr};
        node->getChildren(*tree.allocator, children);
        OctreeNode* childNode = children[static_cast<std::size_t>(slot)];
        if (childNode == nullptr) {
            if (allowAbsentTarget &&
                std::fabs(childEdge - targetLength) <= eps) {
                Path path;
                path.node = nullptr;
                path.parent = node;
                path.parentSlot = static_cast<std::uint8_t>(slot);
                path.cube = child;
                path.isRoot = false;
                if (std::fabs(childMin.x - targetMin.x) > eps ||
                    std::fabs(childMin.y - targetMin.y) > eps ||
                    std::fabs(childMin.z - targetMin.z) > eps) {
                    return ChunkResult::fail(
                        ChunkErrorCode::BoundsMismatch,
                        "chunk cube minimum differs from resolved octant", key);
                }
                out = path;
                return ChunkResult::ok();
            }
            return ChunkResult::fail(
                ChunkErrorCode::ChunkNotFound,
                allowAbsentTarget ? "parent anchor path is absent"
                                  : "chunk subtree root is absent",
                key);
        }
        parent = node;
        parentSlot = static_cast<std::uint8_t>(slot);
        node = childNode;
        current = child;
    }
    if (std::fabs(current.getLengthX() - targetLength) > eps) {
        return ChunkResult::fail(ChunkErrorCode::BoundsMismatch,
                                 "chunk cube length is not octave-aligned", key);
    }
    const glm::vec3 currentMin = current.getMin();
    if (std::fabs(currentMin.x - targetMin.x) > eps ||
        std::fabs(currentMin.y - targetMin.y) > eps ||
        std::fabs(currentMin.z - targetMin.z) > eps) {
        return ChunkResult::fail(ChunkErrorCode::BoundsMismatch,
                                 "chunk cube minimum differs from octree cell",
                                 key);
    }
    out.node = node;
    out.parent = parent;
    out.parentSlot = parentSlot;
    out.cube = current;
    out.isRoot = parent == nullptr;
    return ChunkResult::ok();
}

ChunkResult validateSubtree(Octree& tree, OctreeNode* root,
                            const BoundingCube& rootCube, ChunkOctreeAttachment::Measure& measure) {
    measure = {};
    struct Entry {
        OctreeNode* node = nullptr;
        BoundingCube cube;
    };
    std::unordered_set<const OctreeNode*> seen;
    std::vector<Entry> stack;
    stack.push_back({root, rootCube});
    seen.insert(root);
    while (!stack.empty()) {
        Entry entry = stack.back();
        stack.pop_back();
        if (entry.node == nullptr) continue;
        ++measure.nodes;
        if (entry.node->blockId != UINT_MAX) {
            ++measure.childBlocks;
        }
        OctreeNode* children[8] = {nullptr, nullptr, nullptr, nullptr,
                                   nullptr, nullptr, nullptr, nullptr};
        entry.node->getChildren(*tree.allocator, children);
        for (int i = 0; i < 8; ++i) {
            OctreeNode* child = children[i];
            if (child == nullptr) continue;
            if (!seen.insert(child).second) {
                return ChunkResult::fail(
                    ChunkErrorCode::InvalidTopology,
                    "chunk subtree contains a cycle or shared child");
            }
            stack.push_back({child, entry.cube.getChild(static_cast<uint>(i))});
        }
    }
    measure.logicalBytes =
        measure.nodes * sizeof(OctreeNode) +
        measure.childBlocks * sizeof(ChildBlock);
    return ChunkResult::ok();
}

SpaceType spaceTypeFromBits(std::uint8_t bits) {
    if ((bits & 0x1u) != 0u) return SpaceType::Solid;
    if ((bits & 0x2u) != 0u) return SpaceType::Empty;
    return SpaceType::Surface;
}

} // namespace

ChunkResult ChunkOctreeAttachment::probe(Octree& tree, const ChunkKey& key,
                                         const glm::vec3& cubeMin,
                                         float cubeLength, bool& exists,
                                         bool& isRoot, Measure& measure) {
    exists = false;
    isRoot = false;
    measure = {};
    try {
        std::shared_lock<std::shared_mutex> lock(tree.treeMutex);
        Path path;
        ChunkResult result = resolvePath(tree, key, cubeMin, cubeLength,
                                         false, path);
        if (!result.success) {
            if (result.error.code == ChunkErrorCode::ChunkNotFound &&
                !tree.root) {
                return result;
            }
            return result;
        }
        exists = path.node != nullptr;
        isRoot = path.isRoot;
        if (exists) {
            result = validateSubtree(tree, path.node, path.cube, measure);
            if (!result.success) {
                result.error.key = key;
                return result;
            }
        }
        return ChunkResult::ok();
    } catch (const std::exception& exception) {
        return ChunkResult::fail(ChunkErrorCode::InvalidTopology,
                                 exception.what(), key);
    }
}

ChunkResult ChunkOctreeAttachment::detachLocked(
    Octree& tree, const ChunkKey& key, const glm::vec3& cubeMin,
    float cubeLength, Measure& removed) {
    removed = {};
    try {
        Path path;
        ChunkResult result = resolvePath(tree, key, cubeMin, cubeLength,
                                         false, path);
        if (!result.success) return result;
        if (path.isRoot) {
            return ChunkResult::fail(ChunkErrorCode::UnsupportedOperation,
                                     "root/skeleton chunk cannot be detached",
                                     key);
        }
        if (path.parent == nullptr || path.node == nullptr) {
            return ChunkResult::fail(ChunkErrorCode::ChunkNotFound,
                                     "chunk parent anchor is missing", key);
        }
        ChildBlock* parentBlock = nullptr;
        if (path.parent->blockId == UINT_MAX) {
            return ChunkResult::fail(ChunkErrorCode::ChunkNotFound,
                                     "chunk parent child block is missing",
                                     key);
        }
        parentBlock = tree.allocator->childAllocator.getFromIndex(
            path.parent->blockId);
        if (parentBlock == nullptr ||
            parentBlock->children[path.parentSlot] == UINT_MAX) {
            return ChunkResult::fail(ChunkErrorCode::ChunkNotFound,
                                     "chunk parent child link is absent", key);
        }
        const uint expectedIndex = tree.allocator->getIndex(path.node);
        if (parentBlock->children[path.parentSlot] != expectedIndex) {
            return ChunkResult::fail(ChunkErrorCode::InvalidTopology,
                                     "chunk parent link index mismatch", key);
        }
        result = validateSubtree(tree, path.node, path.cube, removed);
        if (!result.success) {
            result.error.key = key;
            removed = {};
            return result;
        }
        // All validation passed: mutate the tree.
        parentBlock->set(path.parentSlot, nullptr, *tree.allocator);
        if (parentBlock->isEmpty()) {
            path.parent->clear(*tree.allocator, nullptr);
        }
        path.node->clear(*tree.allocator, nullptr);
        tree.allocator->deallocate(path.node);
        tree.noteStructureChanged();
        return ChunkResult::ok();
    } catch (const std::exception& exception) {
        removed = {};
        return ChunkResult::fail(ChunkErrorCode::InvalidTopology,
                                 exception.what(), key);
    }
}

ChunkResult ChunkOctreeAttachment::attachLocked(
    Octree& tree, const ChunkKey& key, const glm::vec3& cubeMin,
    float cubeLength, const ChunkSnapshot& snapshot, Measure& attached) {
    attached = {};
    if (!(snapshot.key == key)) {
        return ChunkResult::fail(ChunkErrorCode::KeyMismatch,
                                 "snapshot key does not match target chunk",
                                 key, snapshot.revision);
    }
    if (std::bit_cast<std::uint32_t>(snapshot.cubeMin.x) !=
            std::bit_cast<std::uint32_t>(cubeMin.x) ||
        std::bit_cast<std::uint32_t>(snapshot.cubeMin.y) !=
            std::bit_cast<std::uint32_t>(cubeMin.y) ||
        std::bit_cast<std::uint32_t>(snapshot.cubeMin.z) !=
            std::bit_cast<std::uint32_t>(cubeMin.z) ||
        std::bit_cast<std::uint32_t>(snapshot.cubeLength) !=
            std::bit_cast<std::uint32_t>(cubeLength)) {
        return ChunkResult::fail(ChunkErrorCode::BoundsMismatch,
                                 "snapshot bounds do not match chunk bounds",
                                 key, snapshot.revision);
    }
    if (snapshot.payloadKind != ChunkPayloadKind::OctreeGzip ||
        snapshot.payloadVersion != 1u || snapshot.nodes.empty()) {
        return ChunkResult::fail(
            ChunkErrorCode::UnsupportedOperation,
            "only exact OCTREE_GZIP snapshots can be attached", key,
            snapshot.revision);
    }
    const ChunkError validation = snapshot.validate();
    if (!validation.ok()) return ChunkResult::fail(validation);
    if (snapshot.nodes.size() > 10000000u) {
        return ChunkResult::fail(ChunkErrorCode::SizeLimitExceeded,
                                 "snapshot node count exceeds index limit",
                                 key, snapshot.revision);
    }

    try {
        Path path;
        ChunkResult result = resolvePath(tree, key, cubeMin, cubeLength, true,
                                         path);
        if (!result.success) return result;
        if (path.isRoot) {
            return ChunkResult::fail(ChunkErrorCode::UnsupportedOperation,
                                     "root/skeleton chunk cannot be attached",
                                     key, snapshot.revision);
        }
        if (path.parent == nullptr) {
            return ChunkResult::fail(ChunkErrorCode::ChunkNotFound,
                                     "parent anchor is missing for page-in",
                                     key, snapshot.revision);
        }
        if (path.node != nullptr) {
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "target chunk cell already has a node",
                                     key, snapshot.revision);
        }
        ChildBlock* parentBlock = nullptr;
        bool parentBlockCreated = false;
        if (path.parent->blockId != UINT_MAX) {
            parentBlock = tree.allocator->childAllocator.getFromIndex(
                path.parent->blockId);
            if (parentBlock == nullptr) {
                return ChunkResult::fail(ChunkErrorCode::InvalidTopology,
                                         "parent child block index is stale",
                                         key, snapshot.revision);
            }
            if (parentBlock->children[path.parentSlot] != UINT_MAX) {
                return ChunkResult::fail(
                    ChunkErrorCode::InvalidState,
                    "parent anchor slot is already occupied", key,
                    snapshot.revision);
            }
        }

        const std::size_t count = snapshot.nodes.size();
        std::vector<OctreeNode*> nodes(count, nullptr);
        std::vector<ChildBlock*> blocks(count, nullptr);
        const auto rollback = [&]() {
            for (ChildBlock* block : blocks) {
                if (block != nullptr)
                    tree.allocator->childAllocator.deallocate(block);
            }
            if (parentBlockCreated && parentBlock != nullptr)
                tree.allocator->childAllocator.deallocate(parentBlock);
            for (OctreeNode* node : nodes) {
                if (node != nullptr) tree.allocator->deallocate(node);
            }
            tree.reclaimEmptySlabs();
        };

        const auto failWith = [&](ChunkErrorCode code, const std::string& msg) {
            rollback();
            return ChunkResult::fail(code, msg, key, snapshot.revision);
        };

        for (std::size_t i = 0; i < count; ++i) {
            nodes[i] = tree.allocator->allocate();
            if (nodes[i] == nullptr) {
                return failWith(ChunkErrorCode::MemoryBudgetUnavailable,
                                "page-in node allocation denied");
            }
        }
        for (std::size_t i = 0; i < count; ++i) {
            const ChunkNodeRecord& record = snapshot.nodes[i];
            float sdf[8];
            for (int j = 0; j < 8; ++j)
                sdf[j] = std::bit_cast<float>(
                    record.sdfBits[static_cast<std::size_t>(j)]);
            const glm::vec2 data(
                std::bit_cast<float>(record.dataBits[0]),
                std::bit_cast<float>(record.dataBits[1]));
            const glm::vec3 hsv(
                std::bit_cast<float>(record.hsvBits[0]),
                std::bit_cast<float>(record.hsvBits[1]),
                std::bit_cast<float>(record.hsvBits[2]));
            const bool chunk = (record.bits & 0x80u) != 0u;
            const SpaceType type = spaceTypeFromBits(record.bits);
            nodes[i]->setState(type, sdf, chunk, record.lod, record.chunkLod,
                               record.brushIndex, hsv, record.textureType,
                               data);
            // setState derives type/chunk bits; restore the complete packed
            // byte and exact LOD/version metadata.
            nodes[i]->bits = record.bits;
            nodes[i]->lod = record.lod;
            nodes[i]->chunkLod = record.chunkLod;
            nodes[i]->version = snapshot.nodeVersions[i];
        }
        for (std::size_t i = 0; i < count; ++i) {
            const ChunkNodeRecord& record = snapshot.nodes[i];
            bool hasChild = false;
            for (std::uint32_t child : record.children) {
                if (child != ChunkNodeRecord::kNoChild) {
                    hasChild = true;
                    break;
                }
            }
            if (!hasChild) continue;
            ChildBlock* block = tree.allocator->childAllocator.allocate();
            if (block == nullptr) {
                return failWith(ChunkErrorCode::MemoryBudgetUnavailable,
                                "page-in child-block allocation denied");
            }
            blocks[i] = block;
            block->init();
            for (std::size_t slot = 0; slot < 8; ++slot) {
                const std::uint32_t childIndex = record.children[slot];
                if (childIndex == ChunkNodeRecord::kNoChild) continue;
                if (childIndex >= count) {
                    return failWith(ChunkErrorCode::InvalidTopology,
                                    "snapshot child index out of range");
                }
                block->set(static_cast<uint>(slot), nodes[childIndex],
                           *tree.allocator);
            }
            nodes[i]->blockId =
                tree.allocator->childAllocator.getIndex(block);
        }

        if (parentBlock == nullptr) {
            parentBlock = tree.allocator->childAllocator.allocate();
            if (parentBlock == nullptr) {
                return failWith(ChunkErrorCode::MemoryBudgetUnavailable,
                                "page-in parent child-block allocation denied");
            }
            parentBlockCreated = true;
            parentBlock->init();
        }

        // Publish the complete staged subtree by linking the parent slot last.
        parentBlock->set(path.parentSlot, nodes[0], *tree.allocator);
        if (parentBlockCreated) {
            path.parent->blockId =
                tree.allocator->childAllocator.getIndex(parentBlock);
        }
        tree.noteStructureChanged();
        attached.nodes = count;
        attached.childBlocks = 0;
        for (ChildBlock* block : blocks) {
            if (block != nullptr) ++attached.childBlocks;
        }
        attached.logicalBytes = attached.nodes * sizeof(OctreeNode) +
                                attached.childBlocks * sizeof(ChildBlock);
        return ChunkResult::ok();
    } catch (const std::exception& exception) {
        attached = {};
        return ChunkResult::fail(ChunkErrorCode::InternalError,
                                 exception.what(), key, snapshot.revision);
    }
}
