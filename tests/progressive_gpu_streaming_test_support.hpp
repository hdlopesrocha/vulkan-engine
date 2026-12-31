#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "src/geometry/octree/raymarch/progressive/ProgressiveTableBuilder.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuAbi.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuRepresentationMetadata.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuStreamingConfig.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuUploadPlanBuilder.hpp"
#include "tests/progressive_lod_test_support.hpp"

namespace progressive_gpu_streaming_test_support {

using namespace progressive_test_support;

inline ProgressiveGpuStreamingConfig smallConfig() {
    ProgressiveGpuStreamingConfig config;
    config.maxNodes = 256u;
    config.maxRoots = 8u;
    config.maxUploadOpsPerPump = 64u;
    config.maxUploadBytesPerPump = 256u * 1024u;
    config.maxOutstandingBatches = 4u;
    config.maxStagingBytes = 512u * 1024u;
    config.maxStagingBlocks = 64u;
    config.maxUnpublishedRepresentations = 2u;
    config.maxRetiredRepresentations = 4u;
    config.fullReplacementByteFraction = 0.75;
    config.maxIncrementalRanges = 64u;
    config.coalesceGapBytes = 512u;
    return config;
}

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

inline bool captureRoots(
    const std::vector<std::unique_ptr<FixtureTree>>& fixtures,
    const ProgressiveSourceIdentity& source, ProgressiveNodeSet& out) {
    if (fixtures.empty()) return false;
    std::vector<ProgressiveLayerRoot> roots;
    std::vector<ProgressiveNode> nodes;
    for (const auto& fixture : fixtures) {
        ProgressiveNodeSet captured;
        if (ProgressiveOctreeCapture::captureInitialNodeSet(
                *fixture->tree, fixture->layerId, fixture->rendererKind,
                fixture->rootIdentity, source, captured) !=
            ProgressiveStatus::Ok)
            return false;
        roots.push_back(captured.roots().front());
        nodes.push_back(captured.nodes().front());
    }
    return ProgressiveNodeSet::create(source, roots, nodes, {}, out) ==
           ProgressiveStatus::Ok;
}

inline bool expandOneParent(
    const std::vector<std::unique_ptr<FixtureTree>>& fixtures,
    const ProgressiveSourceIdentity& source, const WorkIdentity& parentId,
    ProgressiveNodeSet& out) {
    if (fixtures.empty()) return false;
    const FixtureTree* matched = nullptr;
    for (const auto& fixture : fixtures) {
        if (fixture->layerId == static_cast<std::int32_t>(parentId.layerId())) {
            matched = fixture.get();
            break;
        }
    }
    if (!matched || !matched->tree || !matched->tree->root) return false;
    const OctreeNode* parent = matched->tree->root;
    // The support fixtures use root or child slot 4; derive the parent path
    // from the Morton code path length using WorkIdentity workId is not
    // uniquely invertible, so callers pass root or slot 4 via identity lookup.
    if (parentId == matched->rootIdentity) {
        // root
    } else {
        std::shared_lock<std::shared_mutex> lock(matched->tree->treeMutex);
        OctreeNode* children[8] = {};
        parent->getChildren(*matched->tree->allocator, children);
        parent = nullptr;
        for (int slot = 0; slot < 8; ++slot) {
            if (!children[slot]) continue;
            const WorkIdentity candidate =
                childIdentitiesFor(matched->rootIdentity)[static_cast<std::size_t>(slot)];
            if (candidate == parentId) {
                parent = children[slot];
                break;
            }
        }
        if (!parent) return false;
    }
    BoundingCube parentCube = matched->rootCube;
    if (parentId != matched->rootIdentity) parentCube = parentCube.getChild(4);
    const std::array<WorkIdentity, 8> childIds = childIdentitiesFor(parentId);
    ProgressiveChildGroup group;
    std::vector<ProgressiveNode> children;
    if (ProgressiveOctreeCapture::captureDirectChildrenAtPath(
            *matched->tree, parentId == matched->rootIdentity
                                ? std::vector<std::uint8_t>{}
                                : std::vector<std::uint8_t>{4u},
            parentId, childIds, source, group, children) != ProgressiveStatus::Ok)
        return false;
    (void)parent;
    (void)parentCube;
    ProgressiveRepresentationController controller(out, source);
    if (controller.stageRefinement(parentId, group, children, source) !=
        ProgressiveStatus::Ok)
        return false;
    if (controller.evaluateEligibility(source) != ProgressiveStatus::Ok)
        return false;
    if (controller.commit(source) != ProgressiveStatus::Ok) return false;
    out = controller.current();
    return out.initialized();
}

inline bool buildTable(const ProgressiveNodeSet& set,
                       const ProgressiveGpuStreamingConfig& config,
                       OctreeRaymarchTable& out) {
    ProgressiveDiagnostic diagnostic;
    return ProgressiveTableBuilder::build(set, config.maxNodes, config.maxRoots,
                                          out, &diagnostic) ==
           ProgressiveStatus::Ok;
}

inline OctreeRaymarchTable copyTable(const OctreeRaymarchTable& in) {
    return in;
}

inline void mutateNodeSdf(OctreeRaymarchTable& table, std::size_t nodeIndex,
                          float value) {
    if (nodeIndex < table.nodes.size())
        table.nodes[nodeIndex].sdf0.x = value;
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

}  // namespace progressive_gpu_streaming_test_support
