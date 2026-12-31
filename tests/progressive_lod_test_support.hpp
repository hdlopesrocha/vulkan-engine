#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <deque>
#include <initializer_list>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/types/BrushIndex.hpp"
#include "src/core/types/SpaceType.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeNode.hpp"
#include "src/geometry/octree/raymarch/OctreeRaymarchTable.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveNodeRecord.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveOctreeCapture.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveSourceIdentity.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveChildGroup.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveNode.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveNodeSet.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveRepresentationController.hpp"
#include "src/geometry/octree/traversal/WorkIdentity.hpp"

namespace progressive_test_support {

inline std::array<float, 8> surfaceSdf(float salt) {
    // x bit (corner bit 2) controls sign: corners 0..3 negative, 4..7 positive.
    std::array<float, 8> sdf{};
    for (int i = 0; i < 8; ++i)
        sdf[static_cast<std::size_t>(i)] =
            ((i & 4) != 0 ? 1.0f : -1.0f) * (1.0f + salt * 0.125f) +
            static_cast<float>(i) * 0.01f;
    return sdf;
}

inline std::array<float, 8> nonSurfaceSdf(SpaceType type, float salt) {
    std::array<float, 8> sdf{};
    const float base = type == SpaceType::Solid ? -1.5f : 1.5f;
    for (int i = 0; i < 8; ++i)
        sdf[static_cast<std::size_t>(i)] =
            base + salt * 0.25f + static_cast<float>(i) * 0.02f;
    return sdf;
}

inline WorkIdentity identityForPath(std::initializer_list<int> slots,
                                    std::uint32_t layerId) {
    MortonCode code = MortonCode::root();
    std::uint64_t workId = 1u;
    for (int slot : slots) {
        MortonCode child;
        (void)code.tryChild(static_cast<std::uint8_t>(slot), child);
        code = child;
        workId = workId * 9u + static_cast<std::uint64_t>(slot + 1);
    }
    return WorkIdentity(code, layerId, workId);
}

inline std::array<WorkIdentity, 8> childIdentitiesFor(
    const WorkIdentity& parent) {
    std::array<WorkIdentity, 8> ids{};
    for (int slot = 0; slot < 8; ++slot) {
        MortonCode childMorton;
        if (!parent.mortonCode().tryChild(static_cast<std::uint8_t>(slot),
                                          childMorton)) {
            ids[static_cast<std::size_t>(slot)] = WorkIdentity{};
            continue;
        }
        const std::uint64_t workId =
            parent.workId() * 9u + static_cast<std::uint64_t>(slot + 1);
        ids[static_cast<std::size_t>(slot)] =
            WorkIdentity(childMorton, parent.layerId(), workId);
    }
    return ids;
}

inline void setRecordPayload(OctreeNode& node, SpaceType type,
                             const std::array<float, 8>& sdf, int salt) {
    float values[8];
    for (std::size_t i = 0; i < 8; ++i) values[i] = sdf[i];
    const bool chunk = (salt % 3) == 0;
    const std::uint8_t lod = static_cast<std::uint8_t>(1u + (salt % 4));
    const std::uint8_t chunkLod = static_cast<std::uint8_t>(salt % 3);
    const int brush = (salt % 5 == 0) ? makeProceduralBrush(7 + salt % 11)
                                      : 3 + salt % 17;
    const glm::vec3 hsv(0.1f * static_cast<float>(salt % 7),
                        0.4f + 0.03f * static_cast<float>(salt % 5),
                        0.6f);
    const int texture = (salt * 3) % 11;
    const glm::vec2 data(0.5f + 0.1f * static_cast<float>(salt % 4),
                         1.25f + 0.05f * static_cast<float>(salt % 3));
    node.setState(type, values, chunk, lod, chunkLod, brush, hsv, texture,
                  data);
}

struct FixtureTree {
    std::unique_ptr<Octree> tree;
    std::int32_t layerId = 0;
    std::uint32_t rendererKind = 0u;
    WorkIdentity rootIdentity;
    BoundingCube rootCube;
};

// Deterministic manual octree fixture: root + all 8 direct children stored;
// child slot 4 is non-leaf with all 8 grandchildren stored. Slot types:
// 0 Surface, 1 Surface, 2 Solid, 3 Empty, 4 Surface (non-leaf), 5 Surface,
// 6 Solid, 7 Empty; grandchildren slots 0/5 Surface, others alternating
// Solid/Empty. All child records preserve distinct payloads.
inline std::unique_ptr<FixtureTree> makeFixtureTree(std::int32_t layerId,
                                                    std::uint32_t rendererKind,
                                                    const glm::vec3& cubeMin) {
    auto fixture = std::make_unique<FixtureTree>();
    fixture->layerId = layerId;
    fixture->rendererKind = rendererKind;
    fixture->rootCube = BoundingCube(cubeMin, 8.0f);
    fixture->tree = std::make_unique<Octree>(fixture->rootCube, 2.0f);
    Octree& tree = *fixture->tree;
    fixture->rootIdentity =
        identityForPath({}, static_cast<std::uint32_t>(layerId));

    OctreeNode* root = tree.root;
    if (!root || !tree.allocator) return fixture;
    setRecordPayload(*root, SpaceType::Surface, surfaceSdf(0.0f), 1);
    root->setLod(5);
    root->setChunkLod(2);

    OctreeNode* children[8] = {};
    const std::array<SpaceType, 8> childTypes = {
        SpaceType::Surface, SpaceType::Surface, SpaceType::Solid,
        SpaceType::Empty,   SpaceType::Surface, SpaceType::Surface,
        SpaceType::Solid,   SpaceType::Empty};
    for (int slot = 0; slot < 8; ++slot) {
        children[slot] = tree.allocator->allocate();
        if (!children[slot]) continue;
        const SpaceType type = childTypes[static_cast<std::size_t>(slot)];
        const int salt = 2 + slot;
        if (type == SpaceType::Surface)
            setRecordPayload(*children[slot], type, surfaceSdf(salt), salt);
        else
            setRecordPayload(*children[slot], type,
                             nonSurfaceSdf(type, static_cast<float>(salt)),
                             salt);
    }
    if (!root->setChildren(*tree.allocator, children)) return fixture;

    // Child slot 4: all eight grandchildren stored.
    OctreeNode* grandchildren[8] = {};
    for (int slot = 0; slot < 8; ++slot) {
        grandchildren[slot] = tree.allocator->allocate();
        if (!grandchildren[slot]) continue;
        const bool surface = slot == 0 || slot == 5;
        const int salt = 20 + slot * 3;
        if (surface)
            setRecordPayload(*grandchildren[slot], SpaceType::Surface,
                             surfaceSdf(static_cast<float>(salt)), salt);
        else {
            const SpaceType type =
                (slot % 2 == 0) ? SpaceType::Solid : SpaceType::Empty;
            setRecordPayload(*grandchildren[slot], type,
                             nonSurfaceSdf(type, static_cast<float>(salt)),
                             salt);
        }
    }
    if (!children[4]->setChildren(*tree.allocator, grandchildren))
        return fixture;
    return fixture;
}

inline std::vector<std::unique_ptr<FixtureTree>> makeFixtureTrees() {
    std::vector<std::unique_ptr<FixtureTree>> result;
    result.push_back(
        makeFixtureTree(0, 0u, glm::vec3(0.0f, 0.0f, 0.0f)));
    result.push_back(
        makeFixtureTree(1, 1u, glm::vec3(16.0f, 0.0f, 0.0f)));
    return result;
}

inline const OctreeNode* findFixtureNode(
    const Octree& tree, std::initializer_list<int> slots) {
    std::shared_lock<std::shared_mutex> lock(tree.treeMutex);
    const OctreeNode* node = tree.root;
    if (!node || !tree.allocator) return nullptr;
    for (int slot : slots) {
        if (!node || node->isLeaf()) return nullptr;
        OctreeNode* children[8] = {};
        node->getChildren(*tree.allocator, children);
        node = children[slot];
    }
    return node;
}

struct BaselineLayerSpec {
    std::int32_t layerId = 0;
    std::uint32_t rendererKind = 0u;
    const Octree* tree = nullptr;
};

namespace baseline_detail {

using BrushMask = std::array<std::uint64_t, 8>;

inline void noteBrush(BrushMask& procedural, BrushMask& loaded, int brush) {
    if (!isValidBrush(brush)) return;
    const std::uint32_t base =
        static_cast<std::uint32_t>(brushBaseIndex(brush));
    if (base >= 512u) return;
    BrushMask& target = isProceduralBrush(brush) ? procedural : loaded;
    target[base >> 6] |= std::uint64_t{1} << (base & 63u);
}

inline std::vector<std::uint32_t> procBases(const BrushMask& mask) {
    std::vector<std::uint32_t> result;
    for (std::uint32_t word = 0; word < mask.size(); ++word) {
        std::uint64_t bits = mask[word];
        while (bits != 0u) {
            const std::uint32_t bit =
                static_cast<std::uint32_t>(std::countr_zero(bits));
            result.push_back(word * 64u + bit);
            bits &= bits - 1u;
        }
    }
    return result;
}

inline std::vector<std::int32_t> refBrushes(const BrushMask& procedural,
                                            const BrushMask& loaded) {
    std::vector<std::int32_t> result;
    for (std::uint32_t word = 0; word < procedural.size(); ++word) {
        std::uint64_t bits = procedural[word] | loaded[word];
        while (bits != 0u) {
            const std::uint32_t bit =
                static_cast<std::uint32_t>(std::countr_zero(bits));
            const std::uint32_t base = word * 64u + bit;
            const std::uint64_t bitMask = std::uint64_t{1} << bit;
            if ((loaded[word] & bitMask) != 0u)
                result.push_back(static_cast<std::int32_t>(base));
            if ((procedural[word] & bitMask) != 0u)
                result.push_back(makeProceduralBrush(static_cast<int>(base)));
            bits &= bits - 1u;
        }
    }
    std::sort(result.begin(), result.end());
    return result;
}

inline OctreeRaymarchNode makeBaselineRecord(const OctreeNode& node,
                                             const BoundingCube& cube) {
    OctreeRaymarchNode rec{};
    const float* sdf = node.sdfData();
    for (int i = 0; i < 4; ++i) rec.sdf0[i] = sdf[i];
    for (int i = 0; i < 4; ++i) rec.sdf1[i] = sdf[i + 4];
    rec.cubeMinSize = glm::vec4(cube.getMin(), cube.getLengthX());
    rec.meta = glm::ivec4(static_cast<std::int32_t>(node.getLod()), 0,
                          node.getBrush(),
                          node.isLeaf()
                              ? static_cast<std::int32_t>(
                                    OctreeRaymarchTable::FLAG_LEAF)
                              : 0);
    rec.hsv0 = glm::vec4(node.getHSV(),
                         static_cast<float>(node.getTextureType()));
    rec.hsv1 = glm::vec4(node.getData(), 0.0f, 0.0f);
    return rec;
}

}  // namespace baseline_detail

// Test-side mirror of the audited LocalScene full-table BFS builder over
// exact Octree fixtures, using the real OctreeRaymarchTable structures and
// patchers. LocalScene's builder is a file-local static function coupled to
// LocalScene layers; this mirror preserves its record/BFS/mask semantics for
// standalone CPU parity comparison.
inline bool buildBaselineFullTable(
    const std::vector<BaselineLayerSpec>& layers, std::size_t maxNodes,
    OctreeRaymarchTable& out) {
    using namespace baseline_detail;
    out.clear();
    if (maxNodes == 0u || layers.empty()) return false;
    for (const BaselineLayerSpec& spec : layers) {
        if (!spec.tree || !spec.tree->root || !spec.tree->allocator) continue;
        const Octree& tree = *spec.tree;
        std::shared_lock<std::shared_mutex> lock(tree.treeMutex);
        if (tree.root->getType() != SpaceType::Surface) continue;
        const BoundingCube rootCube = static_cast<const BoundingCube&>(tree);
        const std::size_t layerStart = out.nodes.size();
        if (layerStart >= maxNodes) return false;
        const uint32_t rootIndex = static_cast<uint32_t>(layerStart);
        out.nodes.push_back(makeBaselineRecord(*tree.root, rootCube));
        BrushMask procMask{};
        BrushMask loadedMask{};
        noteBrush(procMask, loadedMask, tree.root->getBrush());
        OctreeRaymarchRoot rootEntry{};
        rootEntry.nodeIndex = rootIndex;
        rootEntry.layerId = spec.layerId;
        rootEntry.kind = spec.rendererKind;

        glm::vec3 surfaceMin(0.0f);
        glm::vec3 surfaceMax(0.0f);
        bool haveSurfaceCube = false;
        auto addCube = [&](const BoundingCube& cube) {
            if (!haveSurfaceCube) {
                surfaceMin = cube.getMin();
                surfaceMax = cube.getMax();
                haveSurfaceCube = true;
            } else {
                surfaceMin = glm::min(surfaceMin, cube.getMin());
                surfaceMax = glm::max(surfaceMax, cube.getMax());
            }
        };
        struct Pending {
            OctreeNode* node;
            BoundingCube cube;
            uint32_t vectorIndex;
        };
        std::deque<Pending> queue;
        queue.push_back(Pending{tree.root, rootCube, rootIndex});
        while (!queue.empty()) {
            const Pending cur = queue.front();
            queue.pop_front();
            const bool nodeIsLeaf = cur.node->isLeaf();
            if (nodeIsLeaf) continue;
            OctreeNode* children[8] = {};
            cur.node->getChildren(*tree.allocator, children);
            for (int slot = 0; slot < 8; ++slot) {
                OctreeNode* child = children[slot];
                if (child == nullptr) continue;
                const SpaceType childType = child->getType();
                if (childType != SpaceType::Surface) {
                    octree_raymarch::setChildType(
                        out.nodes, cur.vectorIndex, slot,
                        static_cast<uint32_t>(childType));
                    continue;
                }
                if (out.nodes.size() >= maxNodes) {
                    octree_raymarch::setPrunedChild(out.nodes, cur.vectorIndex,
                                                    slot);
                    addCube(cur.cube.getChild(slot));
                    continue;
                }
                const BoundingCube childCube = cur.cube.getChild(slot);
                const uint32_t childIndex =
                    static_cast<uint32_t>(out.nodes.size());
                out.nodes.push_back(makeBaselineRecord(*child, childCube));
                noteBrush(procMask, loadedMask, child->getBrush());
                octree_raymarch::setChild(out.nodes, cur.vectorIndex, slot,
                                          static_cast<int32_t>(childIndex));
                addCube(childCube);
                queue.push_back(Pending{child, childCube, childIndex});
            }
        }
        if (!haveSurfaceCube) {
            surfaceMin = rootCube.getMin();
            surfaceMax = rootCube.getMax();
        }
        rootEntry.surfaceMin = glm::vec4(surfaceMin, 0.0f);
        rootEntry.surfaceMax = glm::vec4(surfaceMax, 0.0f);
        out.layerRoots.push_back(rootEntry);
        out.layerProceduralBrushes.push_back(procBases(procMask));
        out.layerBrushIndices.push_back(refBrushes(procMask, loadedMask));
    }
    out.rebuildActiveProceduralBrushes();
    out.incrementalSafe = false;
    out.layerSignature = 0u;
    return !out.nodes.empty();
}

// Builds the fully converged progressive node set over fixture trees by
// capturing each root and repeatedly staging/eligibility/committing exact
// direct-child groups through the real controller/capture APIs.
inline bool buildConvergedFixtureNodeSet(
    const std::vector<std::unique_ptr<FixtureTree>>& fixtures,
    const ProgressiveSourceIdentity& source,
    ProgressiveNodeSet& outConverged,
    ProgressiveRepresentationController& controller) {
    if (fixtures.empty()) return false;
    std::vector<ProgressiveLayerRoot> roots;
    std::vector<ProgressiveNode> nodes;
    for (const auto& fixture : fixtures) {
        ProgressiveNodeSet rootSet;
        const ProgressiveStatus captureStatus =
            ProgressiveOctreeCapture::captureInitialNodeSet(
                *fixture->tree, fixture->layerId, fixture->rendererKind,
                fixture->rootIdentity, source, rootSet);
        if (captureStatus != ProgressiveStatus::Ok) return false;
        roots.push_back(rootSet.roots().front());
        nodes.push_back(rootSet.nodes().front());
    }
    ProgressiveNodeSet initial;
    if (ProgressiveNodeSet::create(source, roots, nodes, {}, initial) !=
        ProgressiveStatus::Ok)
        return false;
    controller = ProgressiveRepresentationController(initial, source);

    struct PendingParent {
        const FixtureTree* fixture;
        WorkIdentity identity;
        std::vector<int> path;
    };
    std::deque<PendingParent> pending;
    for (const auto& fixture : fixtures) {
        pending.push_back(PendingParent{fixture.get(),
                                        fixture->rootIdentity, {}});
    }
    std::size_t expansions = 0u;
    while (!pending.empty()) {
        const PendingParent parent = pending.front();
        pending.pop_front();
        const OctreeNode* node = nullptr;
        {
            // Locate parent pointer from fixture tree for short capture lock.
            std::vector<int> path = parent.path;
            if (path.empty()) {
                std::shared_lock<std::shared_mutex> lock(
                    parent.fixture->tree->treeMutex);
                node = parent.fixture->tree->root;
            } else {
                std::shared_lock<std::shared_mutex> lock(
                    parent.fixture->tree->treeMutex);
                const OctreeNode* current = parent.fixture->tree->root;
                for (int slot : path) {
                    if (!current || current->isLeaf()) {
                        current = nullptr;
                        break;
                    }
                    OctreeNode* children[8] = {};
                    current->getChildren(
                        *parent.fixture->tree->allocator, children);
                    current = children[slot];
                }
                node = current;
            }
        }
        if (!node) return false;
        if (node->isLeaf()) continue;
        const std::array<WorkIdentity, 8> childIds =
            childIdentitiesFor(parent.identity);
        // Derive parent cube from path.
        BoundingCube parentCube = parent.fixture->rootCube;
        for (int slot : parent.path)
            parentCube = parentCube.getChild(slot);
        ProgressiveChildGroup group;
        std::vector<ProgressiveNode> childNodes;
        const ProgressiveStatus captureStatus =
            ProgressiveOctreeCapture::captureDirectChildren(
                *parent.fixture->tree, *node, parentCube, parent.identity,
                childIds, source, group, childNodes);
        if (captureStatus != ProgressiveStatus::Ok) return false;
        const ProgressiveStatus stageStatus = controller.stageRefinement(
            parent.identity, group, childNodes, source);
        if (stageStatus != ProgressiveStatus::Ok) return false;
        if (controller.evaluateEligibility(source) != ProgressiveStatus::Ok)
            return false;
        if (controller.commit(source) != ProgressiveStatus::Ok) return false;
        ++expansions;
        for (std::size_t slot = 0; slot < 8; ++slot) {
            if (group.slotReadiness[slot] !=
                RefinementReadiness::ExactSurface)
                continue;
            const WorkIdentity childId = *group.slotChild[slot];
            bool childIsLeaf = true;
            for (const ProgressiveNode& childNode : childNodes) {
                if (childNode.identity == childId) {
                    childIsLeaf = childNode.record.sourceLeaf;
                    break;
                }
            }
            if (!childIsLeaf) {
                std::vector<int> childPath = parent.path;
                childPath.push_back(static_cast<int>(slot));
                pending.push_back(PendingParent{
                    parent.fixture, childId, std::move(childPath)});
            }
        }
        if (expansions > 128u) return false;
    }
    outConverged = controller.current();
    return outConverged.initialized();
}

inline ProgressiveSourceIdentity fixtureSourceIdentity(
    const std::vector<std::unique_ptr<FixtureTree>>& fixtures) {
    ProgressiveSourceIdentity source;
    source.contentEpoch = 7u;
    source.treeGeneration =
        fixtures.empty() ? 1u : fixtures.front()->tree->structureGeneration();
    source.sourceRevision = 3u;
    source.sourceSnapshotId = 11u;
    return source;
}

}  // namespace progressive_test_support
