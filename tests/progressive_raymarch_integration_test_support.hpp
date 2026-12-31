#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/geometry/octree/raymarch/progressive/ProgressiveTableBuilder.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveTableParity.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveRaymarchShaderContract.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveRaymarchTableValidator.hpp"
#include "tests/progressive_lod_test_support.hpp"

namespace progressive_raymarch_test_support {

using namespace progressive_test_support;

inline ProgressiveSourceIdentity sourceFor(std::uint64_t epoch,
                                           std::uint64_t treeGen = 1u,
                                           std::uint64_t rev = 1u,
                                           std::uint64_t snap = 1u) {
    ProgressiveSourceIdentity source;
    source.contentEpoch = epoch;
    source.treeGeneration = treeGen;
    source.sourceRevision = rev;
    source.sourceSnapshotId = snap;
    return source;
}

inline bool tableBytesEqual(const OctreeRaymarchTable& a,
                            const OctreeRaymarchTable& b) {
    return a.nodes.size() == b.nodes.size() &&
           a.layerRoots.size() == b.layerRoots.size() &&
           (a.nodes.empty() ||
            std::memcmp(a.nodes.data(), b.nodes.data(),
                        a.nodes.size() * sizeof(OctreeRaymarchNode)) == 0) &&
           (a.layerRoots.empty() ||
            std::memcmp(a.layerRoots.data(), b.layerRoots.data(),
                        a.layerRoots.size() * sizeof(OctreeRaymarchRoot)) == 0);
}

inline ProgressiveGpuRepresentationMetadata metadataFor(
    const ProgressiveNodeSet& set, const OctreeRaymarchTable& table,
    std::uint64_t bindingToken = 1u) {
    ProgressiveGpuRepresentationMetadata meta;
    meta.version = set.version();
    meta.sourceIdentity = set.sourceIdentity();
    meta.sceneBindingToken = bindingToken;
    meta.abiVersion = ProgressiveGpuAbi::kAbiVersion;
    meta.nodeCount = static_cast<std::uint32_t>(table.nodes.size());
    meta.rootCount = static_cast<std::uint32_t>(table.layerRoots.size());
    meta.tableHash = octreeRaymarchTableHash(table);
    meta.nodeCapacityBytes =
        static_cast<std::uint64_t>(table.nodes.size()) *
        ProgressiveGpuAbi::kNodeBytes;
    meta.rootCapacityBytes =
        static_cast<std::uint64_t>(table.layerRoots.size()) *
        ProgressiveGpuAbi::kRootBytes;
    meta.state = ProgressiveGpuRepresentationState::Published;
    return meta;
}

struct CpuTraversalResult {
    enum class Kind : std::uint8_t { Empty, Solid, Surface, PrunedFallback };
    Kind kind = Kind::Empty;
    std::uint32_t node = 0u;
    std::vector<std::uint8_t> path;
    bool usedParentFallback = false;
};

// Reference CPU model of the shader's descent contract: stored surface
// children descend, Empty/Solid child-type slots skip by classification,
// pruned Surface slots keep the parent's trilinear field, and invalid surface
// references conservatively keep the parent field rather than turning empty.
inline CpuTraversalResult traverseTablePoint(
    const OctreeRaymarchTable& table, std::uint32_t rootNode, glm::vec3 p) {
    CpuTraversalResult result;
    result.node = rootNode;
    if (rootNode >= table.nodes.size()) return result;
    for (int depth = 0; depth < 32; ++depth) {
        const OctreeRaymarchNode& node = table.nodes[result.node];
        const std::uint32_t mask =
            static_cast<std::uint32_t>(node.hsv1.w + 0.5f);
        const std::uint32_t flags = static_cast<std::uint32_t>(node.meta.w);
        if ((flags & ProgressiveRaymarchShaderContract::kFlagLeaf) != 0u ||
            mask == 0u) {
            result.kind = CpuTraversalResult::Kind::Surface;
            return result;
        }
        const glm::vec3 mn(node.cubeMinSize);
        const float half = node.cubeMinSize.w * 0.5f;
        const int slot = (p.x >= mn.x + half ? 4 : 0) +
                         (p.y >= mn.y + half ? 2 : 0) +
                         (p.z >= mn.z + half ? 1 : 0);
        const std::uint32_t bit = 1u << slot;
        if ((mask & bit) != 0u) {
            const std::uint32_t below =
                static_cast<std::uint32_t>(std::popcount(mask & (bit - 1u)));
            const std::uint32_t child =
                static_cast<std::uint32_t>(node.meta.y) + below;
            if (child < table.nodes.size()) {
                result.path.push_back(static_cast<std::uint8_t>(slot));
                result.node = child;
                continue;
            }
            result.kind = CpuTraversalResult::Kind::PrunedFallback;
            result.usedParentFallback = true;
            return result;
        }
        const bool pruned =
            (flags & (1u << (ProgressiveRaymarchShaderContract::kPrunedChildShift +
                             static_cast<std::uint32_t>(slot)))) != 0u;
        const std::uint32_t type =
            (flags >>
             (ProgressiveRaymarchShaderContract::kChildTypeShift +
              static_cast<std::uint32_t>(slot) * 2u)) &
            3u;
        if (pruned || type == ProgressiveRaymarchShaderContract::kTypeSurface) {
            result.kind = CpuTraversalResult::Kind::PrunedFallback;
            result.usedParentFallback = true;
            return result;
        }
        result.kind = type == ProgressiveRaymarchShaderContract::kTypeSolid
                          ? CpuTraversalResult::Kind::Solid
                          : CpuTraversalResult::Kind::Empty;
        return result;
    }
    result.kind = CpuTraversalResult::Kind::Surface;
    return result;
}

inline bool buildIntermediateWithUnavailable(
    const std::unique_ptr<FixtureTree>& fixture,
    const ProgressiveSourceIdentity& source, const WorkIdentity& rootId,
    const WorkIdentity& unavailableParent, ProgressiveNodeSet& out) {
    // Start with a root-expanded set and then add one parent where one slot is
    // KnownUnavailableSurface (pruned parent-field fallback) alongside exact
    // surface children and exact Empty/Solid slots.
    ProgressiveNodeSet base;
    if (ProgressiveOctreeCapture::captureInitialNodeSet(
            *fixture->tree, fixture->layerId, fixture->rendererKind, rootId,
            source, base) != ProgressiveStatus::Ok)
        return false;
    const std::array<WorkIdentity, 8> rootChildren =
        childIdentitiesFor(rootId);
    ProgressiveChildGroup rootGroup;
    std::vector<ProgressiveNode> rootNodes;
    if (ProgressiveOctreeCapture::captureDirectChildrenAtPath(
            *fixture->tree, {}, rootId, rootChildren, source, rootGroup,
            rootNodes) != ProgressiveStatus::Ok)
        return false;
    ProgressiveNodeSet rootExpanded;
    if (ProgressiveNodeSet::expandParentChildren(
            base, rootId, rootGroup, rootNodes, rootExpanded) !=
        ProgressiveStatus::Ok)
        return false;
    const std::array<WorkIdentity, 8> childIds =
        childIdentitiesFor(unavailableParent);
    ProgressiveChildGroup group;
    std::vector<ProgressiveNode> childNodes;
    if (ProgressiveOctreeCapture::captureDirectChildrenAtPath(
            *fixture->tree, {4u}, unavailableParent, childIds, source, group,
            childNodes) != ProgressiveStatus::Ok)
        return false;
    // Mark the non-leaf surface slot 4 unavailable (pruned fallback) and keep
    // the other exact children; the Task D table builder must encode pruned
    // bits instead of Empty/Solid for that slot.
    std::vector<ProgressiveNode> filtered;
    for (std::size_t slot = 0u; slot < 8u; ++slot) {
        if (slot == 4u) {
            group.slotReadiness[slot] = RefinementReadiness::KnownUnavailableSurface;
            group.slotChild[slot].reset();
            continue;
        }
        if (group.slotReadiness[slot] == RefinementReadiness::ExactSurface) {
            const WorkIdentity childId = childIds[slot];
            for (const ProgressiveNode& child : childNodes) {
                if (child.identity == childId) {
                    filtered.push_back(child);
                    break;
                }
            }
        }
    }
    return ProgressiveNodeSet::expandParentChildren(
               rootExpanded, unavailableParent, group, filtered, out) ==
           ProgressiveStatus::Ok;
}

}  // namespace progressive_raymarch_test_support
