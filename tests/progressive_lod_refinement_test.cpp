// CPU-only acceptance suite for Phase 6B Task D: progressive LOD refinement,
// exact direct-child representation transition, immutable node sets/deltas,
// fallback policy, deterministic versioning, Task C integration and CPU
// raymarch table parity. No Vulkan/GPU/renderer/window dependencies.
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/types/BrushIndex.hpp"
#include "src/core/types/SpaceType.hpp"
#include "src/geometry/octree/morton/MortonCode.hpp"
#include "src/geometry/octree/raymarch/OctreeRaymarchTable.hpp"
#include "src/geometry/octree/raymarch/progressive/NodeSetDelta.hpp"
#include "src/geometry/octree/raymarch/progressive/ParentFallbackDisposition.hpp"
#include "src/geometry/octree/raymarch/progressive/ParentFallbackPolicy.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveChildGroup.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveDeltaOperation.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveLayerRoot.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveNode.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveNodeRecord.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveNodeSet.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveOctreeCapture.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveRepresentationController.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveSourceIdentity.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveStatus.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveTableBuilder.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveTableParity.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveVersion.hpp"
#include "src/geometry/octree/traversal/CameraPriorityEvaluator.hpp"
#include "src/geometry/octree/traversal/CameraPrioritySnapshot.hpp"
#include "src/geometry/octree/traversal/CameraPrioritySnapshotParameters.hpp"
#include "src/geometry/octree/traversal/CameraPriorityStatus.hpp"
#include "src/geometry/octree/traversal/CameraProjectionType.hpp"
#include "src/geometry/octree/traversal/CellPriorityInput.hpp"
#include "src/geometry/octree/traversal/CellReadiness.hpp"
#include "src/geometry/octree/traversal/FrameBudget.hpp"
#include "src/geometry/octree/traversal/FrameScheduleResult.hpp"
#include "src/geometry/octree/traversal/HierarchicalWorkScheduler.hpp"
#include "src/geometry/octree/traversal/SchedulerConfig.hpp"
#include "src/geometry/octree/traversal/SchedulerStatus.hpp"
#include "src/geometry/octree/traversal/WorkCandidateInput.hpp"
#include "src/geometry/octree/traversal/WorkClass.hpp"
#include "src/geometry/octree/traversal/WorkIdentity.hpp"
#include "src/geometry/octree/traversal/WorkItem.hpp"
#include "src/geometry/octree/traversal/WorkState.hpp"
#include "tests/progressive_lod_test_support.hpp"

namespace {

using namespace progressive_test_support;

int checks = 0;
int failures = 0;

void check(bool condition, const char* what) {
    ++checks;
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

WorkIdentity makeId(std::initializer_list<std::uint8_t> octants,
                    std::uint32_t layer, std::uint64_t workId) {
    MortonCode code = MortonCode::root();
    for (std::uint8_t octant : octants) {
        MortonCode child;
        const bool ok = code.tryChild(octant, child);
        check(ok, "test morton child");
        code = child;
    }
    return WorkIdentity(code, layer, workId);
}

ProgressiveNodeRecord makeModelRecord(const WorkIdentity& identity,
                                      const BoundingCube& cube, int salt,
                                      bool sourceLeaf) {
    (void)identity;
    ProgressiveNodeRecord record;
    record.cubeMin = cube.getMin();
    record.cubeSize = cube.getLengthX();
    record.sdf = surfaceSdf(static_cast<float>(salt));
    record.brushIndex = 3 + salt % 19;
    record.textureType = salt % 7;
    record.hsv = glm::vec3(0.05f * static_cast<float>(salt % 9), 0.5f, 0.25f);
    record.uvData = glm::vec2(1.0f + 0.1f * static_cast<float>(salt % 5),
                              2.0f + 0.25f * static_cast<float>(salt % 3));
    record.lod = static_cast<std::uint8_t>(1u + salt % 6);
    record.chunkLod = static_cast<std::uint8_t>(salt % 4);
    record.inverseLipschitz = 0.0f;
    record.payloadDerived = false;
    record.sourceChunk = (salt % 4) == 0;
    record.sourceLeaf = sourceLeaf;
    record.sourceType = SpaceType::Surface;
    return record;
}

ProgressiveNode makeModelNode(const WorkIdentity& identity,
                              const BoundingCube& cube, int salt,
                              bool sourceLeaf) {
    return ProgressiveNode{identity,
                           makeModelRecord(identity, cube, salt, sourceLeaf)};
}

ProgressiveNodeSet makeRootSet(const ProgressiveSourceIdentity& source,
                               std::int32_t layerId,
                               std::uint32_t rendererKind,
                               const BoundingCube& rootCube,
                               const WorkIdentity& rootId, int salt = 0) {
    ProgressiveLayerRoot root{rootId, layerId, rendererKind};
    ProgressiveNode node = makeModelNode(rootId, rootCube, salt, false);
    ProgressiveNodeSet set;
    const ProgressiveStatus status = ProgressiveNodeSet::create(
        source, {root}, {node}, {}, set);
    check(status == ProgressiveStatus::Ok, "model root set create ok");
    return set;
}

WorkIdentity childIdentity(const WorkIdentity& parent, int slot) {
    MortonCode childMorton;
    const bool ok = parent.mortonCode().tryChild(
        static_cast<std::uint8_t>(slot), childMorton);
    check(ok, "model child morton");
    const std::uint64_t workId =
        parent.workId() * 9u + static_cast<std::uint64_t>(slot + 1);
    return WorkIdentity(childMorton, parent.layerId(), workId);
}

struct GroupPlan {
    ProgressiveChildGroup group;
    std::vector<ProgressiveNode> childRecords;
};

GroupPlan makeGroupPlan(
    const ProgressiveNode& parentNode,
    const std::array<RefinementReadiness, 8>& readiness, int saltBase,
    int leafDepthLimit = 0) {
    GroupPlan plan;
    plan.group.parent = parentNode.identity;
    plan.group.expanded = true;
    const BoundingCube parentCube(parentNode.record.cubeMin,
                                  parentNode.record.cubeSize);
    for (int slot = 0; slot < 8; ++slot) {
        const RefinementReadiness slotReadiness =
            readiness[static_cast<std::size_t>(slot)];
        plan.group.slotReadiness[static_cast<std::size_t>(slot)] =
            slotReadiness;
        if (slotReadiness != RefinementReadiness::ExactSurface) continue;
        const WorkIdentity childId = childIdentity(parentNode.identity, slot);
        const BoundingCube childCube = parentCube.getChild(slot);
        const bool leaf = leafDepthLimit > 0 &&
                          static_cast<int>(childId.mortonCode().depth()) >=
                              leafDepthLimit;
        ProgressiveNode child = makeModelNode(
            childId, childCube, saltBase + slot * 3, leaf);
        plan.group.slotChild[static_cast<std::size_t>(slot)] = childId;
        plan.childRecords.push_back(child);
    }
    return plan;
}

std::array<RefinementReadiness, 8> allReadiness(
    RefinementReadiness value) {
    std::array<RefinementReadiness, 8> result{};
    result.fill(value);
    return result;
}

std::array<RefinementReadiness, 8> nonSurfaceReadiness() {
    std::array<RefinementReadiness, 8> result{};
    for (int i = 0; i < 8; ++i) {
        result[static_cast<std::size_t>(i)] =
            (i % 2 == 0) ? RefinementReadiness::ExactNonSurfaceEmpty
                         : RefinementReadiness::ExactNonSurfaceSolid;
    }
    return result;
}

std::array<RefinementReadiness, 8> mixedReadiness() {
    return {RefinementReadiness::ExactSurface,
            RefinementReadiness::ExactNonSurfaceEmpty,
            RefinementReadiness::ExactSurface,
            RefinementReadiness::KnownUnavailableSurface,
            RefinementReadiness::ExactNonSurfaceSolid,
            RefinementReadiness::ExactSurface,
            RefinementReadiness::KnownUnavailableSurface,
            RefinementReadiness::ExactNonSurfaceEmpty};
}

bool sameRecordBits(const ProgressiveNodeRecord& a,
                    const ProgressiveNodeRecord& b) {
    if (a.cubeMin != b.cubeMin || a.cubeSize != b.cubeSize ||
        a.brushIndex != b.brushIndex || a.textureType != b.textureType ||
        a.hsv != b.hsv || a.uvData != b.uvData || a.lod != b.lod ||
        a.chunkLod != b.chunkLod || a.inverseLipschitz != b.inverseLipschitz ||
        a.resolvedMaterialIndex != b.resolvedMaterialIndex ||
        a.payloadDerived != b.payloadDerived ||
        a.sourceChunk != b.sourceChunk || a.sourceLeaf != b.sourceLeaf ||
        a.sourceType != b.sourceType)
        return false;
    return std::memcmp(a.sdf.data(), b.sdf.data(), sizeof(a.sdf)) == 0;
}

void testLifecycle() {
    const ProgressiveSourceIdentity source{7u, 5u, 3u, 11u};
    const BoundingCube rootCube(glm::vec3(0.0f), 8.0f);
    const WorkIdentity rootId = makeId({}, 0u, 1u);
    const ProgressiveNodeSet initial = makeRootSet(source, 0, 0u, rootCube,
                                                   rootId);
    check(initial.initialized(), "13.1 initial set initialized");
    check(initial.validate() == ProgressiveStatus::Ok,
          "13.1 initial set valid");
    check(initial.verifyVersion(), "13.1 initial version verifies");

    ProgressiveRepresentationController controller(initial, source);
    check(controller.hasValidRepresentation(), "13.1 controller valid");
    check(controller.state() ==
              ProgressiveRepresentationState::CoarseValid,
          "13.1 initial coarse state");
    const ProgressiveVersion v0 = controller.current().version();
    const ProgressiveNodeSet initialCopy = controller.current();

    check(controller.markDetailWanted(rootId) == ProgressiveStatus::Ok,
          "13.1 detail wanted ok");
    check(controller.state() ==
              ProgressiveRepresentationState::DetailWanted,
          "13.1 detail wanted state");
    check(controller.markDataUnavailable(rootId) == ProgressiveStatus::Ok,
          "13.1 data unavailable ok");
    check(controller.state() ==
              ProgressiveRepresentationState::DataUnavailable,
          "13.1 data unavailable state");
    check(controller.current().sameContent(initialCopy),
          "13.1 demand states preserve current");

    const ProgressiveNode rootNode = initial.nodes().front();
    GroupPlan complete = makeGroupPlan(rootNode, mixedReadiness(), 10);
    std::array<RefinementReadiness, 8> partial = mixedReadiness();
    partial[2] = RefinementReadiness::Loading;
    GroupPlan loadingPlan = makeGroupPlan(rootNode, partial, 10);
    check(controller.stageRefinement(rootId, loadingPlan.group,
                                     loadingPlan.childRecords, source) ==
              ProgressiveStatus::IncompleteChildGroup,
          "13.1 loading child defers");
    check(controller.state() ==
              ProgressiveRepresentationState::DataUnavailable,
          "13.1 loading state data unavailable");
    check(!controller.hasStagedCandidate(), "13.1 loading not staged");
    check(controller.current().sameContent(initialCopy),
          "13.1 loading preserves current");

    partial = mixedReadiness();
    partial[5] = RefinementReadiness::Unknown;
    GroupPlan unknownPlan = makeGroupPlan(rootNode, partial, 10);
    check(controller.stageRefinement(rootId, unknownPlan.group,
                                     unknownPlan.childRecords, source) ==
              ProgressiveStatus::IncompleteChildGroup,
          "13.1 unknown child defers");
    check(controller.current().sameContent(initialCopy),
          "13.1 unknown preserves current");

    ProgressiveSourceIdentity staleSource = source;
    staleSource.contentEpoch = 8u;
    check(controller.stageRefinement(rootId, complete.group,
                                     complete.childRecords, staleSource) ==
              ProgressiveStatus::StaleSource,
          "13.1 stale source stage rejected");
    check(controller.state() == ProgressiveRepresentationState::Rejected,
          "13.1 stale stage rejected state");
    check(controller.current().sameContent(initialCopy),
          "13.1 stale stage preserves current");

    check(controller.stageRefinement(rootId, complete.group,
                                     complete.childRecords, source) ==
              ProgressiveStatus::Ok,
          "13.1 complete stage ok");
    check(controller.state() == ProgressiveRepresentationState::Staged,
          "13.1 staged state");
    check(controller.hasStagedCandidate(), "13.1 staged present");
    check(controller.current().version() == v0 &&
              controller.current().sameContent(initialCopy),
          "13.1 staging does not mutate current");
    check(controller.stagedDelta().previousVersion() == v0,
          "13.1 staged delta base version");
    check(controller.commit(source) == ProgressiveStatus::NotEligible,
          "13.1 commit before eligible not allowed");
    check(controller.state() == ProgressiveRepresentationState::Staged,
          "13.1 not eligible keeps staged state");
    check(controller.current().sameContent(initialCopy),
          "13.1 not eligible preserves current");
    check(controller.evaluateEligibility(source) == ProgressiveStatus::Ok,
          "13.1 eligibility ok");
    check(controller.state() == ProgressiveRepresentationState::Eligible,
          "13.1 eligible state");
    check(controller.commit(source) == ProgressiveStatus::Ok,
          "13.1 commit ok");
    check(controller.state() == ProgressiveRepresentationState::Published,
          "13.1 published state");
    const ProgressiveVersion v1 = controller.current().version();
    check(v1 != v0, "13.1 version advanced");
    check(controller.current().validate() == ProgressiveStatus::Ok,
          "13.1 committed valid");
    check(controller.current().findChildGroup(rootId) != nullptr,
          "13.1 committed has group");
    check(controller.current().findNode(rootId) != nullptr,
          "13.1 parent kept after commit");
    check(controller.retiredSnapshotCount() == 1u,
          "13.1 previous snapshot retired");
    check(controller.findRetired(v0) != nullptr &&
              controller.findRetired(v0)->sameContent(initialCopy),
          "13.1 retired snapshot immutable");
    check(controller.stateOfVersion(v0) ==
              ProgressiveRepresentationState::Retired,
          "13.1 retired version state");
    check(controller.stateOfVersion(v1) ==
              ProgressiveRepresentationState::Published,
          "13.1 current version state");

    // Cancel and reject preserve current; fresh source recovery.
    ProgressiveRepresentationController second(initial, source);
    check(second.markDetailWanted(rootId) == ProgressiveStatus::Ok,
          "13.1 second detail wanted");
    check(second.stageRefinement(rootId, complete.group,
                                 complete.childRecords, source) ==
              ProgressiveStatus::Ok,
          "13.1 second stage ok");
    check(second.cancelStaged() == ProgressiveStatus::Ok,
          "13.1 cancel staged ok");
    check(second.state() == ProgressiveRepresentationState::CoarseValid &&
              second.current().sameContent(initialCopy) &&
              !second.hasStagedCandidate(),
          "13.1 cancel preserves coarse valid");
    check(second.stageRefinement(rootId, complete.group,
                                 complete.childRecords, source) ==
              ProgressiveStatus::Ok,
          "13.1 second restage ok");
    check(second.rejectStaged() == ProgressiveStatus::Ok,
          "13.1 reject staged ok");
    check(second.state() == ProgressiveRepresentationState::Rejected &&
              second.current().sameContent(initialCopy),
          "13.1 reject preserves current");
    check(second.stageRefinement(rootId, complete.group,
                                 complete.childRecords, source) ==
              ProgressiveStatus::Ok,
          "13.1 second restage2 ok");
    check(second.evaluateEligibility(source) == ProgressiveStatus::Ok,
          "13.1 second eligibility");
    ProgressiveSourceIdentity nextSource = source;
    nextSource.treeGeneration = 6u;
    check(second.setSourceIdentity(nextSource) ==
              ProgressiveStatus::StaleSource,
          "13.1 source change invalidates staged");
    check(second.state() == ProgressiveRepresentationState::Rejected &&
              second.current().sameContent(initialCopy),
          "13.1 source invalidation preserves current");
    ProgressiveNodeSet freshBase;
    check(ProgressiveNodeSet::create(nextSource, initial.roots(),
                                     initial.nodes(), initial.childGroups(),
                                     freshBase) == ProgressiveStatus::Ok,
          "13.1 fresh base create");
    check(second.installFreshBase(freshBase, nextSource) ==
              ProgressiveStatus::Ok,
          "13.1 fresh base installed");
    check(second.current().sourceIdentity() == nextSource &&
              second.current().sameContent(freshBase),
          "13.1 fresh base current valid");
    check(second.stageRefinement(rootId, complete.group,
                                 complete.childRecords, nextSource) ==
              ProgressiveStatus::Ok,
          "13.1 fresh source restage ok");
    check(second.evaluateEligibility(nextSource) == ProgressiveStatus::Ok,
          "13.1 fresh source eligibility");
    check(second.commit(nextSource) == ProgressiveStatus::Ok,
          "13.1 fresh source commit");
    check(second.current().validate() == ProgressiveStatus::Ok,
          "13.1 fresh source current valid after commit");
}

void testSpatialValidation() {
    const ProgressiveSourceIdentity source{1u, 1u, 1u, 1u};
    const BoundingCube rootCube(glm::vec3(0.0f), 8.0f);
    const WorkIdentity rootId = makeId({}, 0u, 1u);
    const ProgressiveNodeSet base = makeRootSet(source, 0, 0u, rootCube,
                                                rootId);
    const ProgressiveNode rootNode = base.nodes().front();

    GroupPlan valid = makeGroupPlan(rootNode, allReadiness(
        RefinementReadiness::ExactSurface), 3);
    check(valid.group.complete(), "13.2 all surface group complete");
    check(valid.group.surfaceChildMask() == 0xFFu,
          "13.2 all surface mask");
    ProgressiveNodeSet expanded;
    check(ProgressiveNodeSet::expandParentChildren(
              base, rootId, valid.group, valid.childRecords, expanded) ==
              ProgressiveStatus::Ok,
          "13.2 valid expansion ok");
    check(expanded.validate() == ProgressiveStatus::Ok &&
              expanded.nodeCount() == 9u,
          "13.2 expanded valid nine nodes");
    std::vector<ProgressiveNode> reversed = valid.childRecords;
    std::reverse(reversed.begin(), reversed.end());
    ProgressiveNodeSet expandedReversed;
    check(ProgressiveNodeSet::expandParentChildren(
              base, rootId, valid.group, reversed, expandedReversed) ==
              ProgressiveStatus::Ok,
          "13.2 reversed records accepted");
    check(expandedReversed.version() == expanded.version() &&
              expandedReversed.sameContent(expanded),
          "13.2 child record insertion order independent");
    // Full create order independence.
    std::vector<ProgressiveLayerRoot> roots = expanded.roots();
    std::vector<ProgressiveNode> nodes = expanded.nodes();
    std::vector<ProgressiveChildGroup> groups = expanded.childGroups();
    std::reverse(nodes.begin(), nodes.end());
    ProgressiveNodeSet recreated;
    check(ProgressiveNodeSet::create(source, roots, nodes, groups,
                                     recreated) == ProgressiveStatus::Ok,
          "13.2 shuffled create ok");
    check(recreated.version() == expanded.version() &&
              recreated.sameContent(expanded),
          "13.2 canonical ordering/version independent of input order");

    // Wrong parent/layer/morton/slot.
    GroupPlan wrongParent = valid;
    wrongParent.group.parent = childIdentity(rootId, 1);
    check(ProgressiveNodeSet::expandParentChildren(
              base, rootId, wrongParent.group, wrongParent.childRecords,
              expandedReversed) == ProgressiveStatus::InvalidParent,
          "13.2 wrong parent rejected");

    GroupPlan wrongLayer = valid;
    WorkIdentity wrongLayerId = *valid.group.slotChild[0];
    wrongLayerId = WorkIdentity(wrongLayerId.mortonCode(), 1u,
                                wrongLayerId.workId());
    wrongLayer.group.slotChild[0] = wrongLayerId;
    wrongLayer.childRecords[0].identity = wrongLayerId;
    check(ProgressiveNodeSet::expandParentChildren(
              base, rootId, wrongLayer.group, wrongLayer.childRecords,
              expandedReversed) == ProgressiveStatus::InvalidChildMorton,
          "13.2 wrong layer child rejected");

    GroupPlan wrongSlot = valid;
    const WorkIdentity childZero = *valid.group.slotChild[0];
    const WorkIdentity childOne = *valid.group.slotChild[1];
    wrongSlot.group.slotChild[0] = childOne;
    wrongSlot.group.slotChild[1] = childZero;
    for (ProgressiveNode& node : wrongSlot.childRecords) {
        if (node.identity == childOne) node.identity = childZero;
        else if (node.identity == childZero) node.identity = childOne;
    }
    check(ProgressiveNodeSet::expandParentChildren(
              base, rootId, wrongSlot.group, wrongSlot.childRecords,
              expandedReversed) == ProgressiveStatus::InvalidChildMorton,
          "13.2 wrong slot morton rejected");

    GroupPlan duplicateSlot = valid;
    duplicateSlot.group.slotChild[1] = duplicateSlot.group.slotChild[0];
    check(duplicateSlot.group.validateStructure() ==
              ProgressiveStatus::DuplicateChildSlot,
          "13.2 duplicate child slot structure rejected");
    check(ProgressiveNodeSet::expandParentChildren(
              base, rootId, duplicateSlot.group, duplicateSlot.childRecords,
              expandedReversed) == ProgressiveStatus::DuplicateChildSlot,
          "13.2 duplicate child slot rejected");

    std::vector<ProgressiveNode> dupRecord = valid.childRecords;
    dupRecord.push_back(valid.childRecords.front());
    check(ProgressiveNodeSet::expandParentChildren(
              base, rootId, valid.group, dupRecord, expandedReversed) ==
              ProgressiveStatus::DuplicateNode,
          "13.2 duplicate child record rejected");

    std::vector<ProgressiveNode> missingRecord = valid.childRecords;
    missingRecord.pop_back();
    check(ProgressiveNodeSet::expandParentChildren(
              base, rootId, valid.group, missingRecord, expandedReversed) ==
              ProgressiveStatus::MissingChildRecord,
          "13.2 missing child record rejected");

    std::vector<ProgressiveNode> extraRecord = valid.childRecords;
    const WorkIdentity extraId = makeId({0u, 0u}, 0u, 999u);
    ProgressiveNode nonSlot = makeModelNode(
        extraId, rootCube.getChild(0).getChild(0), 91, true);
    extraRecord.push_back(nonSlot);
    check(ProgressiveNodeSet::expandParentChildren(
              base, rootId, valid.group, extraRecord, expandedReversed) ==
              ProgressiveStatus::UnexpectedChildRecord,
          "13.2 extra child record rejected");

    GroupPlan wrongBounds = valid;
    wrongBounds.childRecords[0].record.cubeMin += glm::vec3(0.25f, 0.0f, 0.0f);
    check(ProgressiveNodeSet::expandParentChildren(
              base, rootId, wrongBounds.group, wrongBounds.childRecords,
              expandedReversed) == ProgressiveStatus::InvalidChildBounds,
          "13.2 wrong child bounds rejected");
    GroupPlan nonDyadic = valid;
    nonDyadic.childRecords[0].record.cubeSize *= 0.75f;
    check(ProgressiveNodeSet::expandParentChildren(
              base, rootId, nonDyadic.group, nonDyadic.childRecords,
              expandedReversed) == ProgressiveStatus::NonDyadicChildBounds,
          "13.2 non-dyadic child bounds rejected");

    // Root-level validation edge cases.
    ProgressiveNodeSet bad;
    check(ProgressiveNodeSet::create(source, {}, {rootNode}, {}, bad) ==
              ProgressiveStatus::MissingRoot,
          "13.2 empty roots rejected");
    ProgressiveLayerRoot invalidRoot{rootId, 0, 0u};
    WorkIdentity nonRootId = makeId({0u}, 0u, 2u);
    ProgressiveLayerRoot nonRootLayer{nonRootId, 0, 0u};
    check(ProgressiveNodeSet::create(source, {nonRootLayer}, {rootNode}, {},
                                     bad) == ProgressiveStatus::InvalidRoot,
          "13.2 non-root identity root rejected");
    check(ProgressiveNodeSet::create(
              source, {invalidRoot, invalidRoot}, {rootNode}, {}, bad) ==
              ProgressiveStatus::DuplicateRoot,
          "13.2 duplicate root identity rejected");
    check(ProgressiveNodeSet::create(source, {invalidRoot},
                                     {makeModelNode(makeId({0u}, 0u, 5u),
                                                    rootCube.getChild(0), 1,
                                                    true)},
                                     {}, bad) == ProgressiveStatus::MissingRoot,
          "13.2 missing root node rejected");
    WorkIdentity layerRootId = makeId({}, 1u, 2u);
    check(ProgressiveNodeSet::create(
              source, {ProgressiveLayerRoot{layerRootId, 0, 0u}},
              {makeModelNode(layerRootId, rootCube, 1, false)}, {}, bad) ==
              ProgressiveStatus::InvalidRoot,
          "13.2 root layer mismatch rejected");
    GroupPlan leafGroup = makeGroupPlan(rootNode, allReadiness(
        RefinementReadiness::ExactSurface), 5);
    ProgressiveNodeSet leafBase;
    check(ProgressiveNodeSet::create(source, {ProgressiveLayerRoot{rootId, 0, 0u}},
                                     {makeModelNode(rootId, rootCube, 1, true)},
                                     {}, leafBase) == ProgressiveStatus::Ok,
          "13.2 leaf root set valid");
    check(ProgressiveNodeSet::expandParentChildren(
              leafBase, rootId, leafGroup.group, leafGroup.childRecords,
              expandedReversed) == ProgressiveStatus::ParentNotExpandable,
          "13.2 leaf parent expansion rejected");

    // Deep chain up to max Morton depth 21.
    WorkIdentity deepId = rootId;
    BoundingCube deepCube = rootCube;
    ProgressiveNodeSet deepSet = base;
    ProgressiveRepresentationController deepController(deepSet, source);
    for (std::uint32_t depth = 0u;
         depth < MortonCode::kMaxDepth; ++depth) {
        const ProgressiveNode* deepNode =
            deepController.current().findNode(deepId);
        check(deepNode != nullptr, "13.2 deep node exists");
        if (!deepNode) break;
        GroupPlan plan;
        plan.group.parent = deepId;
        plan.group.expanded = true;
        plan.group.slotReadiness.fill(
            RefinementReadiness::ExactNonSurfaceEmpty);
        plan.group.slotReadiness[0] = RefinementReadiness::ExactSurface;
        const WorkIdentity nextId = childIdentity(deepId, 0);
        deepCube = deepCube.getChild(0);
        ProgressiveNode nextNode =
            makeModelNode(nextId, deepCube, 30 + depth, false);
        plan.group.slotChild[0] = nextId;
        plan.childRecords.push_back(nextNode);
        check(deepController.stageRefinement(
                  deepId, plan.group, plan.childRecords, source) ==
                  ProgressiveStatus::Ok,
              "13.2 deep stage ok");
        check(deepController.evaluateEligibility(source) ==
                  ProgressiveStatus::Ok,
              "13.2 deep eligibility ok");
        check(deepController.commit(source) == ProgressiveStatus::Ok,
              "13.2 deep commit ok");
        deepId = nextId;
    }
    const ProgressiveNode* maxDepthNode =
        deepController.current().findNode(deepId);
    check(maxDepthNode != nullptr &&
              maxDepthNode->identity.mortonCode().depth() ==
                  MortonCode::kMaxDepth,
          "13.2 max Morton depth represented");
    if (maxDepthNode) {
        GroupPlan tooDeep;
        tooDeep.group.parent = deepId;
        tooDeep.group.expanded = true;
        tooDeep.group.slotReadiness.fill(
            RefinementReadiness::ExactNonSurfaceEmpty);
        tooDeep.group.slotReadiness[0] = RefinementReadiness::ExactSurface;
        WorkIdentity invalidChild =
            WorkIdentity(deepId.mortonCode(), deepId.layerId(), 777u);
        tooDeep.group.slotChild[0] = invalidChild;
        tooDeep.childRecords.push_back(
            makeModelNode(invalidChild, deepCube.getChild(0), 99, true));
        ProgressiveNodeSet deepOut;
        check(ProgressiveNodeSet::expandParentChildren(
                  deepController.current(), deepId, tooDeep.group,
                  tooDeep.childRecords, deepOut) ==
                  ProgressiveStatus::InvalidChildMorton,
              "13.2 expansion beyond max Morton depth rejected");
    }
}

void testReadinessAndFallback() {
    using ParentFallbackDisposition::EncodeExactEmptyChild;
    using ParentFallbackDisposition::EncodeExactSolidChild;
    using ParentFallbackDisposition::ParentFieldFallbackNodeCapPruned;
    using ParentFallbackDisposition::ParentFieldFallbackProgressiveUnavailable;
    using ParentFallbackDisposition::RejectInvalid;
    using ParentFallbackDisposition::RejectStale;
    using ParentFallbackDisposition::DeferLoading;
    using ParentFallbackDisposition::DeferUnknown;
    using ParentFallbackDisposition::StoreExactSurfaceChild;

    check(ParentFallbackPolicy::classify(
              RefinementReadiness::ExactSurface) ==
              StoreExactSurfaceChild,
          "13.3 exact surface disposition");
    check(ParentFallbackPolicy::classify(
              RefinementReadiness::ExactNonSurfaceEmpty) ==
              EncodeExactEmptyChild,
          "13.3 exact empty disposition");
    check(ParentFallbackPolicy::classify(
              RefinementReadiness::ExactNonSurfaceSolid) ==
              EncodeExactSolidChild,
          "13.3 exact solid disposition");
    check(ParentFallbackPolicy::classify(
              RefinementReadiness::KnownUnavailableSurface) ==
              ParentFieldFallbackProgressiveUnavailable,
          "13.3 known unavailable fallback disposition");
    check(ParentFallbackPolicy::classify(RefinementReadiness::Loading) ==
              DeferLoading,
          "13.3 loading defer disposition");
    check(ParentFallbackPolicy::classify(RefinementReadiness::Unknown) ==
              DeferUnknown,
          "13.3 unknown defer disposition");
    check(ParentFallbackPolicy::classify(
              RefinementReadiness::StaleSource) == RejectStale,
          "13.3 stale reject disposition");
    check(ParentFallbackPolicy::classify(
              RefinementReadiness::InvalidData) == RejectInvalid,
          "13.3 invalid reject disposition");
    check(ParentFallbackDisposition::ParentFieldFallbackNodeCapPruned !=
              ParentFieldFallbackProgressiveUnavailable,
          "13.3 node cap vs progressive fallback distinct hosts");
    check(ParentFallbackPolicy::nodeCapPruned() ==
              ParentFieldFallbackNodeCapPruned,
          "13.3 node cap disposition helper");
    check(ParentFallbackPolicy::canEncodeAsNonSurface(
              RefinementReadiness::ExactNonSurfaceEmpty) &&
              ParentFallbackPolicy::canEncodeAsNonSurface(
                  RefinementReadiness::ExactNonSurfaceSolid),
          "13.3 exact non-surface encodable");
    check(!ParentFallbackPolicy::canEncodeAsNonSurface(
              RefinementReadiness::Unknown) &&
              !ParentFallbackPolicy::canEncodeAsNonSurface(
                  RefinementReadiness::Loading) &&
              !ParentFallbackPolicy::canEncodeAsNonSurface(
                  RefinementReadiness::KnownUnavailableSurface) &&
              !ParentFallbackPolicy::canEncodeAsNonSurface(
                  RefinementReadiness::StaleSource) &&
              !ParentFallbackPolicy::canEncodeAsNonSurface(
                  RefinementReadiness::InvalidData),
          "13.3 unknown/unavailable/loading never Empty/Solid");
    check(ParentFallbackPolicy::usesParentFieldFallback(
              RefinementReadiness::KnownUnavailableSurface) &&
              !ParentFallbackPolicy::usesParentFieldFallback(
                  RefinementReadiness::Unknown),
          "13.3 parent fallback only known unavailable");
    check(ParentFallbackPolicy::nonSurfaceType(
              RefinementReadiness::ExactNonSurfaceSolid) == SpaceType::Solid &&
              ParentFallbackPolicy::nonSurfaceType(
                  RefinementReadiness::ExactNonSurfaceEmpty) ==
                  SpaceType::Empty,
          "13.3 non-surface SpaceType mapping");

    const ProgressiveSourceIdentity source{2u, 1u, 1u, 1u};
    const BoundingCube rootCube(glm::vec3(0.0f), 8.0f);
    const WorkIdentity rootId = makeId({}, 0u, 1u);
    const ProgressiveNodeSet base = makeRootSet(source, 0, 0u, rootCube,
                                                rootId);
    const ProgressiveNode rootNode = base.nodes().front();

    auto stageExpect = [&](const std::array<RefinementReadiness, 8>& readiness,
                           ProgressiveStatus expected, const char* label) {
        ProgressiveRepresentationController controller(base, source);
        GroupPlan plan = makeGroupPlan(rootNode, readiness, 20);
        const ProgressiveStatus status = controller.stageRefinement(
            rootId, plan.group, plan.childRecords, source);
        check(status == expected, label);
        check(controller.current().sameContent(base),
              "13.3 failure preserves base");
    };
    stageExpect(allReadiness(RefinementReadiness::Loading),
                ProgressiveStatus::IncompleteChildGroup,
                "13.3 all loading defers");
    stageExpect(allReadiness(RefinementReadiness::Unknown),
                ProgressiveStatus::IncompleteChildGroup,
                "13.3 all unknown defers");
    stageExpect(allReadiness(RefinementReadiness::StaleSource),
                ProgressiveStatus::StaleChildSource,
                "13.3 stale readiness rejected");
    stageExpect(allReadiness(RefinementReadiness::InvalidData),
                ProgressiveStatus::InvalidChildData,
                "13.3 invalid readiness rejected");

    // Mixed complete group with known unavailable surfaces and exact
    // non-surface types succeeds and records masks.
    GroupPlan mixed = makeGroupPlan(rootNode, mixedReadiness(), 30);
    ProgressiveNodeSet mixedSet;
    check(ProgressiveNodeSet::expandParentChildren(
              base, rootId, mixed.group, mixed.childRecords, mixedSet) ==
              ProgressiveStatus::Ok,
          "13.3 mixed complete group expands");
    const ProgressiveChildGroup* mixedGroup =
        mixedSet.findChildGroup(rootId);
    check(mixedGroup != nullptr, "13.3 mixed group stored");
    if (mixedGroup) {
        check(mixedGroup->surfaceChildMask() ==
                  static_cast<std::uint8_t>((1u << 0) | (1u << 2) | (1u << 5)),
              "13.3 mixed surface mask");
        check(mixedGroup->fallbackMask() ==
                  static_cast<std::uint8_t>((1u << 3) | (1u << 6)),
              "13.3 mixed fallback mask");
        check(mixedGroup->prunedMask() == mixedGroup->fallbackMask(),
              "13.3 fallback/pruned mask alias");
        const auto codes = mixedGroup->childTypeCodes();
        check(codes[0] == 1u && codes[1] == 0u && codes[2] == 1u &&
                  codes[3] == 1u && codes[4] == 2u && codes[5] == 1u &&
                  codes[6] == 1u && codes[7] == 0u,
              "13.3 mixed child type codes");
    }

    // Missing source record / invalid record.
    ProgressiveRepresentationController controller(base, source);
    GroupPlan valid = makeGroupPlan(rootNode, allReadiness(
        RefinementReadiness::ExactSurface), 40);
    std::vector<ProgressiveNode> missing = valid.childRecords;
    missing.pop_back();
    check(controller.stageRefinement(rootId, valid.group, missing, source) ==
              ProgressiveStatus::MissingChildRecord,
          "13.3 missing exact surface record rejected");
    check(controller.current().sameContent(base),
          "13.3 missing record preserves base");
    GroupPlan invalid = valid;
    invalid.childRecords[0].record.sdf[0] =
        std::numeric_limits<float>::quiet_NaN();
    check(controller.stageRefinement(rootId, invalid.group,
                                     invalid.childRecords, source) ==
              ProgressiveStatus::NonFiniteRecord,
          "13.3 invalid child record NaN rejected");
    check(controller.current().sameContent(base),
          "13.3 invalid record preserves base");

    // Node-cap pruning explicit failure vs progressive fallback.
    ProgressiveNodeSet mixedFull = mixedSet;
    OctreeRaymarchTable tableOut;
    tableOut.version = 77u;
    tableOut.nodes.push_back(OctreeRaymarchNode{});
    const std::size_t sentinelNodes = tableOut.nodes.size();
    check(ProgressiveTableBuilder::build(mixedFull, 0u, 1u, tableOut) ==
              ProgressiveStatus::NodeCapExceeded,
          "13.3 cap failure explicit");
    check(tableOut.nodes.size() == sentinelNodes &&
              tableOut.version == 77u,
          "13.3 cap failure leaves output untouched");
    check(ProgressiveTableBuilder::build(mixedFull, 100u, 0u, tableOut) ==
              ProgressiveStatus::RootCapExceeded,
          "13.3 root cap failure explicit");
    check(ProgressiveTableBuilder::build(mixedFull, 100u, 1u, tableOut) ==
              ProgressiveStatus::Ok,
          "13.3 mixed table build ok");
    if (tableOut.nodes.size() == 4u) {
        const OctreeRaymarchNode& rootRecord = tableOut.nodes[0];
        const std::uint32_t flags =
            static_cast<std::uint32_t>(rootRecord.meta.w);
        check((flags & OctreeRaymarchTable::FLAG_LEAF) == 0u,
              "13.3 expanded parent not leaf");
        check(((flags >> OctreeRaymarchTable::PRUNED_CHILD_SHIFT) & 0xFFu) ==
                  ((1u << 3) | (1u << 6)),
              "13.3 progressive fallback uses existing pruned fallback bit");
        const auto childType = [&](int slot) {
            return (flags >> (OctreeRaymarchTable::CHILD_TYPE_SHIFT +
                              slot * 2u)) &
                   3u;
        };
        check(childType(1) == 0u && childType(4) == 2u &&
                  childType(7) == 0u,
              "13.3 exact non-surface types encoded");
    } else {
        check(false, "13.3 mixed table node count");
    }
    const ProgressiveVersion originalVersion = mixedFull.version();
    check(mixedFull.version() == originalVersion &&
              mixedFull.validate() == ProgressiveStatus::Ok,
          "13.3 cap failures do not mutate node set");
}

void testAtomicityAndPayload() {
    const ProgressiveSourceIdentity source{4u, 2u, 6u, 9u};
    const BoundingCube rootCube(glm::vec3(-2.0f, 1.0f, 3.0f), 8.0f);
    const WorkIdentity rootId = makeId({}, 0u, 1u);
    const ProgressiveNodeSet base = makeRootSet(source, 0, 0u, rootCube,
                                                rootId);
    const ProgressiveNode rootNode = base.nodes().front();
    const ProgressiveNodeSet baseCopy = base;
    ProgressiveRepresentationController controller(base, source);
    GroupPlan plan = makeGroupPlan(rootNode, allReadiness(
        RefinementReadiness::ExactSurface), 50);

    check(controller.stageRefinement(rootId, plan.group, plan.childRecords,
                                     source) == ProgressiveStatus::Ok,
          "13.4 stage ok");
    check(controller.current().sameContent(baseCopy),
          "13.4 parent metadata unchanged before commit");
    check(controller.current().findChildGroup(rootId) == nullptr,
          "13.4 group unreachable before commit");
    for (const ProgressiveNode& child : plan.childRecords) {
        check(controller.current().findNode(child.identity) == nullptr,
              "13.4 child record unreachable before commit");
        check(controller.stagedCandidate().findNode(child.identity) !=
                  nullptr,
              "13.4 child record in staged candidate");
    }
    check(controller.stagedDelta().changedNodes() == plan.childRecords,
          "13.4 delta changed nodes exact");
    const auto& operations = controller.stagedDelta().operations();
    check(operations.size() == 9u, "13.4 delta operation count");
    check(!operations.empty() &&
              operations.front().kind ==
                  ProgressiveDeltaOperationKind::ReplaceDirectChildGroup &&
              operations.front().identity == rootId,
          "13.4 delta first op replaces group");
    bool operationsOrdered = true;
    for (std::size_t i = 1; i < operations.size(); ++i) {
        if (operations[i].kind !=
                ProgressiveDeltaOperationKind::InsertChildRecord ||
            operations[i].slot != static_cast<std::int32_t>(i - 1u))
            operationsOrdered = false;
    }
    check(operationsOrdered, "13.4 delta child insert slot order");
    check(controller.stagedDelta().surfaceChildMask() == 0xFFu &&
              controller.stagedDelta().fallbackMask() == 0u,
          "13.4 delta masks exact");
    check(controller.evaluateEligibility(source) == ProgressiveStatus::Ok &&
              controller.commit(source) == ProgressiveStatus::Ok,
          "13.4 commit ok");
    check(controller.current().findChildGroup(rootId) != nullptr &&
              controller.current().nodeCount() == 9u,
          "13.4 committed group and children together");
    const auto committedParent = controller.current().findNode(rootId);
    check(committedParent != nullptr &&
              committedParent->record == rootNode.record,
          "13.4 parent record preserved after commit");
    check(controller.retiredSnapshotCount() == 1u &&
              controller.retiredSnapshots().front().sameContent(baseCopy),
          "13.4 retired snapshot preserved");

    // Multiple independent parent groups and stale delta rejection.
    const WorkIdentity child0 = *plan.group.slotChild[0];
    const WorkIdentity child1 = *plan.group.slotChild[1];
    const ProgressiveNode* child0Node =
        controller.current().findNode(child0);
    const ProgressiveNode* child1Node =
        controller.current().findNode(child1);
    check(child0Node != nullptr && child1Node != nullptr,
          "13.4 children present");
    GroupPlan childPlan0 = makeGroupPlan(*child0Node,
                                         allReadiness(
                                             RefinementReadiness::
                                                 ExactNonSurfaceSolid),
                                         70);
    GroupPlan childPlan1 = makeGroupPlan(*child1Node,
                                         allReadiness(
                                             RefinementReadiness::
                                                 ExactNonSurfaceEmpty),
                                         80);
    check(controller.stageRefinement(child0, childPlan0.group,
                                     childPlan0.childRecords, source) ==
              ProgressiveStatus::Ok,
          "13.4 independent group0 stage");
    check(controller.evaluateEligibility(source) == ProgressiveStatus::Ok &&
              controller.commit(source) == ProgressiveStatus::Ok,
          "13.4 independent group0 commit");
    const ProgressiveVersion afterChild0 =
        controller.current().version();
    const ProgressiveNodeSet baseBeforeChild1 = controller.current();
    check(controller.stageRefinement(child1, childPlan1.group,
                                     childPlan1.childRecords, source) ==
              ProgressiveStatus::Ok,
          "13.4 independent group1 stage");
    const NodeSetDelta deltaForChild1 = controller.stagedDelta();
    check(controller.evaluateEligibility(source) == ProgressiveStatus::Ok &&
              controller.commit(source) == ProgressiveStatus::Ok,
          "13.4 independent group1 commit");
    check(afterChild0 != controller.current().version() &&
              controller.current().findChildGroup(child1) != nullptr,
          "13.4 independent groups both committed");
    const ProgressiveNodeSet advanced = controller.current();
    check(deltaForChild1.validateAgainst(baseBeforeChild1, &advanced) ==
              ProgressiveStatus::Ok,
          "13.4 delta validates against matching base/candidate");
    ProgressiveRepresentationController other(controller.retiredSnapshots()
                                                 .front(),
                                             source);
    check(deltaForChild1.validateAgainst(other.current(), nullptr) ==
              ProgressiveStatus::StaleBaseVersion,
          "13.4 delta rejects stale base version");
    check(deltaForChild1.validateAgainst(advanced, nullptr) ==
              ProgressiveStatus::StaleBaseVersion,
          "13.4 delta rejects already-advanced base");
    check(controller.retiredSnapshotCount() == 3u,
          "13.4 every commit retains previous snapshot");
    for (const ProgressiveNodeSet& retired : controller.retiredSnapshots())
        check(retired.validate() == ProgressiveStatus::Ok,
              "13.4 retired snapshot remains valid");

    // Payload exactness and version normalization.
    ProgressiveNodeRecord special;
    special.cubeMin = glm::vec3(1e20f, -1e-20f, 0.0f);
    special.cubeSize = 1.0f;
    special.sdf = {-0.0f, 1e-30f, -1e30f, 1e30f, 1.0f, -1.0f,
                   std::numeric_limits<float>::infinity(), 0.5f};
    special.brushIndex = makeProceduralBrush(42);
    special.textureType = 1234;
    special.hsv = glm::vec3(-0.0f, 0.75f, 0.5f);
    special.uvData = glm::vec2(3.5f, -0.25f);
    special.lod = 17;
    special.chunkLod = 9;
    special.inverseLipschitz = 0.125f;
    special.resolvedMaterialIndex = 77;
    special.payloadDerived = true;
    special.sourceChunk = true;
    special.sourceLeaf = true;
    special.sourceType = SpaceType::Surface;
    check(special.validate() == ProgressiveStatus::Ok,
          "13.5 special exact payload valid");
    const BoundingCube specialCube(glm::vec3(0.0f), 4.0f);
    const WorkIdentity specialRootId = makeId({}, 0u, 10u);
    const ProgressiveSourceIdentity specialSource{5u, 1u, 1u, 1u};
    ProgressiveNodeSet specialSet;
    check(ProgressiveNodeSet::create(
              specialSource, {ProgressiveLayerRoot{specialRootId, 0, 0u}},
              {ProgressiveNode{specialRootId, special}}, {}, specialSet) ==
              ProgressiveStatus::Ok,
          "13.5 special node set valid");
    if (specialSet.initialized()) {
        OctreeRaymarchTable specialTable;
        check(ProgressiveTableBuilder::build(specialSet, 1u, 1u,
                                             specialTable) ==
                  ProgressiveStatus::Ok,
              "13.5 special table build ok");
        if (!specialTable.nodes.empty()) {
            const OctreeRaymarchNode& n = specialTable.nodes[0];
            check(sameRecordBits(special, specialSet.nodes()[0].record),
                  "13.5 record preserved exact bits");
            check(std::memcmp(&n.sdf0, special.sdf.data(), 4 * sizeof(float)) == 0 &&
                      std::memcmp(&n.sdf1, special.sdf.data() + 4,
                                  4 * sizeof(float)) == 0,
                  "13.5 table SDF corners exact");
            check(n.cubeMinSize ==
                      glm::vec4(special.cubeMin, special.cubeSize),
                  "13.5 table cube exact");
            check(n.meta.x == 77 &&
                      n.meta.z == special.brushIndex &&
                      (static_cast<std::uint32_t>(n.meta.w) &
                       OctreeRaymarchTable::FLAG_LEAF) != 0u &&
                      (static_cast<std::uint32_t>(n.meta.w) &
                       OctreeRaymarchTable::FLAG_PAYLOAD) != 0u,
                  "13.5 derived payload/leaf flags exact");
            check(n.hsv0 == glm::vec4(special.hsv, 1234.0f) &&
                      n.hsv1 == glm::vec4(special.uvData, 0.125f, 0.0f),
                  "13.5 table material/UV/Lipschitz exact");
        }
    }

    // -0/+0 normalization yields identical version; NaN/-Inf rejected.
    ProgressiveNodeRecord minusZero = special;
    minusZero.sdf.fill(0.0f);
    minusZero.sdf[0] = -0.0f;
    minusZero.hsv.x = -0.0f;
    minusZero.cubeMin = glm::vec3(-0.0f, 0.0f, 0.0f);
    ProgressiveNodeRecord plusZero = minusZero;
    plusZero.sdf[0] = 0.0f;
    plusZero.hsv.x = 0.0f;
    plusZero.cubeMin = glm::vec3(0.0f, 0.0f, 0.0f);
    ProgressiveNodeSet setMinus;
    ProgressiveNodeSet setPlus;
    check(ProgressiveNodeSet::create(
              specialSource, {ProgressiveLayerRoot{specialRootId, 0, 0u}},
              {ProgressiveNode{specialRootId, minusZero}}, {}, setMinus) ==
              ProgressiveStatus::Ok &&
              ProgressiveNodeSet::create(
                  specialSource,
                  {ProgressiveLayerRoot{specialRootId, 0, 0u}},
                  {ProgressiveNode{specialRootId, plusZero}}, {}, setPlus) ==
                  ProgressiveStatus::Ok,
          "13.5 zero sign record sets valid");
    check(setMinus.version() == setPlus.version(),
          "13.5 -0/+0 normalized to identical version");
    check(std::signbit(setMinus.nodes()[0].record.sdf[0]) &&
              std::signbit(setMinus.nodes()[0].record.hsv.x),
          "13.5 -0 bits preserved in record");

    ProgressiveNodeRecord invalid = special;
    invalid.sdf[0] = std::numeric_limits<float>::quiet_NaN();
    check(invalid.validate() == ProgressiveStatus::NonFiniteRecord,
          "13.5 NaN SDF rejected");
    invalid = special;
    invalid.sdf[0] = -std::numeric_limits<float>::infinity();
    check(invalid.validate() == ProgressiveStatus::NonFiniteRecord,
          "13.5 -Inf SDF rejected");
    invalid = special;
    invalid.hsv.y = std::numeric_limits<float>::infinity();
    check(invalid.validate() == ProgressiveStatus::NonFiniteRecord,
          "13.5 Inf metadata rejected");
    invalid = special;
    invalid.cubeSize = 0.0f;
    check(invalid.validate() == ProgressiveStatus::InvalidBounds,
          "13.5 zero cube size rejected");
    invalid = special;
    invalid.sourceType = SpaceType::Empty;
    check(invalid.validate() == ProgressiveStatus::InvalidRecord,
          "13.5 non-surface stored record rejected");
    (void)specialCube;
}

void testStaleSourceAndVersion() {
    const ProgressiveSourceIdentity source{9u, 4u, 2u, 8u};
    const BoundingCube rootCube(glm::vec3(0.0f), 8.0f);
    const WorkIdentity rootId = makeId({}, 0u, 1u);
    const ProgressiveNodeSet base = makeRootSet(source, 0, 0u, rootCube,
                                                rootId);
    const ProgressiveNode rootNode = base.nodes().front();
    GroupPlan plan = makeGroupPlan(rootNode, allReadiness(
        RefinementReadiness::ExactSurface), 15);
    const ProgressiveNodeSet baseCopy = base;

    auto mutate = [&](int field) {
        ProgressiveSourceIdentity next = source;
        if (field == 0) next.contentEpoch += 1u;
        if (field == 1) next.treeGeneration += 1u;
        if (field == 2) next.sourceRevision += 1u;
        if (field == 3) next.sourceSnapshotId += 1u;
        return next;
    };
    for (int field = 0; field < 4; ++field) {
        ProgressiveRepresentationController controller(base, source);
        check(controller.stageRefinement(rootId, plan.group,
                                         plan.childRecords, source) ==
                  ProgressiveStatus::Ok,
              "13.6 stage for source field");
        check(controller.evaluateEligibility(source) ==
                  ProgressiveStatus::Ok,
              "13.6 eligibility for source field");
        const ProgressiveSourceIdentity next = mutate(field);
        check(controller.setSourceIdentity(next) ==
                  ProgressiveStatus::StaleSource,
              "13.6 source change invalidates staged");
        check(controller.state() ==
                  ProgressiveRepresentationState::Rejected &&
                  controller.current().sameContent(baseCopy),
              "13.6 source invalidation preserves current");
        check(controller.stageRefinement(rootId, plan.group,
                                         plan.childRecords, source) ==
                  ProgressiveStatus::StaleSource,
              "13.6 stale source stage after token change rejected");
        check(controller.current().sameContent(baseCopy),
              "13.6 stale source stage preserves current");
        ProgressiveNodeSet freshBase;
        check(ProgressiveNodeSet::create(
                  next, base.roots(), base.nodes(), base.childGroups(),
                  freshBase) == ProgressiveStatus::Ok,
              "13.6 fresh base create");
        check(controller.installFreshBase(freshBase, next) ==
                  ProgressiveStatus::Ok,
              "13.6 fresh base install");
        check(controller.stageRefinement(rootId, plan.group,
                                         plan.childRecords, next) ==
                  ProgressiveStatus::Ok,
              "13.6 fresh source restages");
        check(controller.evaluateEligibility(next) == ProgressiveStatus::Ok &&
                  controller.commit(next) == ProgressiveStatus::Ok,
              "13.6 fresh source commits");
        check(controller.current().validate() == ProgressiveStatus::Ok &&
                  controller.current().version() !=
                      freshBase.version(),
              "13.6 fresh source current valid");
        check(controller.findRetired(baseCopy.version()) != nullptr &&
                  controller.findRetired(baseCopy.version())
                      ->sameContent(baseCopy),
              "13.6 old immutable snapshot valid after recovery");
    }

    {
        ProgressiveRepresentationController staleCommitController(base,
                                                                   source);
        check(staleCommitController.stageRefinement(
                  rootId, plan.group, plan.childRecords, source) ==
                  ProgressiveStatus::Ok &&
                  staleCommitController.evaluateEligibility(source) ==
                      ProgressiveStatus::Ok,
              "13.6 stale commit setup");
        const ProgressiveSourceIdentity next = mutate(2);
        check(staleCommitController.commit(next) ==
                  ProgressiveStatus::StaleSource &&
                  staleCommitController.current().sameContent(baseCopy),
              "13.6 stale commit at boundary preserves current");
    }

    // Base version changes after delta construction -> stale base rejected.
    ProgressiveRepresentationController controller(base, source);
    check(controller.stageRefinement(rootId, plan.group, plan.childRecords,
                                     source) == ProgressiveStatus::Ok,
          "13.6 delta stage");
    const NodeSetDelta savedDelta = controller.stagedDelta();
    check(controller.cancelStaged() == ProgressiveStatus::Ok,
          "13.6 cancel after delta saved");
    GroupPlan otherPlan = makeGroupPlan(rootNode, nonSurfaceReadiness(), 33);
    check(controller.stageRefinement(rootId, otherPlan.group,
                                     otherPlan.childRecords, source) ==
              ProgressiveStatus::Ok,
          "13.6 other refinement stage");
    check(controller.evaluateEligibility(source) == ProgressiveStatus::Ok &&
              controller.commit(source) == ProgressiveStatus::Ok,
          "13.6 other refinement commit");
    const ProgressiveNodeSet advanced = controller.current();
    check(savedDelta.validateAgainst(advanced, nullptr) ==
              ProgressiveStatus::StaleBaseVersion,
          "13.6 delta rejects changed base version");
    ProgressiveNodeSet applied;
    check(savedDelta.apply(advanced, applied) ==
              ProgressiveStatus::StaleBaseVersion,
          "13.6 delta apply rejects changed base");
    check(controller.current().sameContent(advanced),
          "13.6 rejected stale delta preserves current");
}

CameraPrioritySnapshot makeTaskBSnapshot(std::uint64_t snapshotId) {
    CameraPrioritySnapshotParameters params;
    params.snapshotId = snapshotId;
    params.position = glm::vec3(0.0f, 0.0f, 4.0f);
    params.forward = glm::vec3(0.0f, 0.0f, -1.0f);
    params.up = glm::vec3(0.0f, 1.0f, 0.0f);
    params.right = glm::vec3(1.0f, 0.0f, 0.0f);
    params.projectionType = CameraProjectionType::Perspective;
    glm::mat4 projection = glm::perspective(
        glm::radians(60.0f), static_cast<float>(1280.0 / 720.0), 0.1f,
        4096.0f);
    projection[1][1] *= -1.0f;
    params.projection = projection;
    params.viewportWidth = 1280u;
    params.viewportHeight = 720u;
    params.lodPixels = 8.0;
    CameraPrioritySnapshot snapshot;
    CameraPriorityStatus status = CameraPriorityStatus::Ok;
    const bool ok = CameraPrioritySnapshot::tryCreate(params, snapshot,
                                                      &status);
    check(ok && status == CameraPriorityStatus::Ok,
          "13.7 task B snapshot valid");
    return snapshot;
}

WorkCandidateInput makeSchedulerCandidate(const WorkIdentity& identity,
                                          const BoundingCube& cube,
                                          bool expandable,
                                          WorkClass workClass,
                                          bool hasParent = false,
                                          WorkIdentity parent = WorkIdentity{}) {
    WorkCandidateInput input;
    input.cell.boundsMin = cube.getMin();
    input.cell.boundsMax = cube.getMax();
    input.cell.morton = identity.mortonCode();
    input.cell.layerId = identity.layerId();
    input.cell.workId = identity.workId();
    input.cell.currentEdgeLength = static_cast<double>(cube.getLengthX());
    input.cell.desiredEdgeLength =
        static_cast<double>(cube.getLengthX()) * 0.5;
    input.cell.readiness = CellReadiness::CpuResident;
    input.cell.lodTargetScale = 1.0;
    input.cell.fairnessAgeBucket = 0u;
    input.hasParent = hasParent;
    input.parent = parent;
    input.workClass = workClass;
    input.estimatedCostUnits = 1u;
    input.expandable = expandable;
    return input;
}

std::string runTaskCReplay() {
    auto fixtures = makeFixtureTrees();
    const FixtureTree& fixture = *fixtures[0];
    const ProgressiveSourceIdentity source = fixtureSourceIdentity(fixtures);
    ProgressiveNodeSet rootSet;
    check(ProgressiveOctreeCapture::captureInitialNodeSet(
              *fixture.tree, fixture.layerId, fixture.rendererKind,
              fixture.rootIdentity, source, rootSet) == ProgressiveStatus::Ok,
          "13.7 replay capture root");
    ProgressiveRepresentationController controller(rootSet, source);
    SchedulerConfig config;
    config.fairnessQuotaPeriodFrames = 0u;
    config.hysteresisRetentionFrames = 0u;
    HierarchicalWorkScheduler scheduler(config);
    const CameraPrioritySnapshot snapshot = makeTaskBSnapshot(400u);
    check(scheduler.insertCandidate(makeSchedulerCandidate(
              fixture.rootIdentity, fixture.rootCube, true, WorkClass::Root)) ==
              SchedulerStatus::Ok,
          "13.7 replay insert root");
    std::ostringstream out;
    const BoundingCube rootCube = fixture.rootCube;
    const OctreeNode* rootNodePtr = findFixtureNode(*fixture.tree, {});
    bool childrenInserted = false;
    for (int frame = 0; frame < 4; ++frame) {
        const FrameBudget budget =
            frame == 0 ? FrameBudget(4u, 0u, 0u, 4u)
                       : FrameBudget(8u, 2u, 4u, 16u);
        const FrameScheduleResult result =
            scheduler.beginFrame(snapshot, budget);
        out << "f" << frame << " " << schedulerStatusName(result.status())
            << " sel=" << result.selectedItemCount() << " exp="
            << result.frontierExpansions() << " def="
            << result.deferredItems() << "\n";
        for (const WorkItem& selected : result.selected()) {
            out << " s " << selected.identity().layerId() << ":"
                << selected.identity().workId() << " "
                << workStateName(selected.state()) << "\n";
        }
        for (const WorkItem& expansion : result.expansionRequests()) {
            out << " e " << expansion.identity().workId() << "\n";
            if (expansion.identity() == fixture.rootIdentity &&
                !childrenInserted) {
                const std::array<WorkIdentity, 8> childIds =
                    childIdentitiesFor(fixture.rootIdentity);
                ProgressiveChildGroup group;
                std::vector<ProgressiveNode> childNodes;
                check(ProgressiveOctreeCapture::captureDirectChildren(
                          *fixture.tree, *rootNodePtr, rootCube,
                          fixture.rootIdentity, childIds, source, group,
                          childNodes) == ProgressiveStatus::Ok,
                      "13.7 replay capture children");
                check(controller.stageRefinement(
                          fixture.rootIdentity, group, childNodes, source) ==
                          ProgressiveStatus::Ok,
                      "13.7 replay stage children");
                check(controller.evaluateEligibility(source) ==
                          ProgressiveStatus::Ok &&
                          controller.commit(source) == ProgressiveStatus::Ok,
                      "13.7 replay commit children");
                for (const ProgressiveNode& childNode : childNodes) {
                    check(scheduler.insertCandidate(makeSchedulerCandidate(
                              childNode.identity,
                              BoundingCube(childNode.record.cubeMin,
                                           childNode.record.cubeSize),
                              !childNode.record.sourceLeaf, WorkClass::Node,
                              true, fixture.rootIdentity)) ==
                              SchedulerStatus::Ok,
                          "13.7 replay insert child");
                }
                childrenInserted = true;
            }
        }
        for (const WorkItem& selected : result.selected())
            check(scheduler.completeWork(selected.identity()) ==
                      SchedulerStatus::Ok,
                  "13.7 replay complete selected");
        out << " state="
            << progressiveRepresentationStateName(controller.state())
            << " v=" << controller.current().version().primary << ":"
            << controller.current().version().secondary << "\n";
    }
    return out.str();
}

void testTaskCIntegration() {
    auto fixtures = makeFixtureTrees();
    const FixtureTree& fixture = *fixtures[0];
    const ProgressiveSourceIdentity source = fixtureSourceIdentity(fixtures);
    ProgressiveNodeSet rootSet;
    check(ProgressiveOctreeCapture::captureInitialNodeSet(
              *fixture.tree, fixture.layerId, fixture.rendererKind,
              fixture.rootIdentity, source, rootSet) == ProgressiveStatus::Ok,
          "13.7 capture root ok");
    ProgressiveRepresentationController controller(rootSet, source);
    const ProgressiveVersion v0 = controller.current().version();

    SchedulerConfig config;
    config.fairnessBucketPerDeferredFrame = 1u;
    config.fairnessBucketCap = 100000;
    config.fairnessQuotaPeriodFrames = 0u;
    config.hysteresisRetentionFrames = 0u;
    HierarchicalWorkScheduler scheduler(config);
    const CameraPrioritySnapshot snapshot = makeTaskBSnapshot(500u);
    const WorkIdentity rootId = fixture.rootIdentity;
    const BoundingCube rootCube = fixture.rootCube;
    check(scheduler.insertCandidate(makeSchedulerCandidate(
              rootId, rootCube, true, WorkClass::Root)) ==
              SchedulerStatus::Ok,
          "13.7 root candidate inserted");

    const FrameScheduleResult evalOnly =
        scheduler.beginFrame(snapshot, FrameBudget(1u, 0u, 0u, 0u));
    check(evalOnly.status() == SchedulerStatus::Ok &&
              evalOnly.candidatesEvaluated() == 1u &&
              evalOnly.selectedItemCount() == 0u &&
              evalOnly.deferredItems() == 1u,
          "13.7 budget exhaustion defers root");
    check(controller.current().version() == v0 &&
              controller.state() ==
                  ProgressiveRepresentationState::CoarseValid,
          "13.7 scheduler eval does not publish representation");

    const FrameScheduleResult expandFrame =
        scheduler.beginFrame(snapshot, FrameBudget(0u, 1u, 1u, 4u));
    check(expandFrame.expansionRequests().size() == 1u &&
              expandFrame.expansionRequests().front().identity() == rootId,
          "13.7 root expansion request consumed");
    check(expandFrame.selectedItemCount() == 1u &&
              expandFrame.selected().front().identity() == rootId,
          "13.7 root selected separately from publication");
    check(expandFrame.expansionRequests().front().expansionRequested(),
          "13.7 expansion request WorkItem flag");
    check(controller.state() == ProgressiveRepresentationState::CoarseValid &&
              controller.current().version() == v0,
          "13.7 expansion request does not publish");

    check(controller.markDetailWanted(rootId) == ProgressiveStatus::Ok,
          "13.7 detail wanted for root");
    check(scheduler.completeWork(rootId) == SchedulerStatus::Ok,
          "13.7 complete root selection");
    check(controller.current().version() == v0 &&
              controller.state() ==
                  ProgressiveRepresentationState::DetailWanted,
          "13.7 completion does not publish representation");
    const auto rootWork = scheduler.findWork(rootId);
    check(rootWork.has_value() &&
              rootWork->state() == WorkState::Completed,
          "13.7 root work completed state");

    const OctreeNode* rootNodePtr = findFixtureNode(*fixture.tree, {});
    const std::array<WorkIdentity, 8> childIds =
        childIdentitiesFor(rootId);
    ProgressiveChildGroup rootGroup;
    std::vector<ProgressiveNode> rootChildNodes;
    check(ProgressiveOctreeCapture::captureDirectChildren(
              *fixture.tree, *rootNodePtr, rootCube, rootId, childIds,
              source, rootGroup, rootChildNodes) == ProgressiveStatus::Ok,
          "13.7 exact fixture child capture ok");
    check(controller.stageRefinement(rootId, rootGroup, rootChildNodes,
                                     source) == ProgressiveStatus::Ok,
          "13.7 stage exact children ok");
    check(controller.evaluateEligibility(source) == ProgressiveStatus::Ok &&
              controller.commit(source) == ProgressiveStatus::Ok,
          "13.7 commit exact children ok");
    check(controller.state() == ProgressiveRepresentationState::Published,
          "13.7 published after explicit commit");
    const ProgressiveVersion v1 = controller.current().version();
    check(controller.current().findNode(rootId) != nullptr &&
              controller.current().findChildGroup(rootId) != nullptr,
          "13.7 parent kept after child representation publish");
    check(controller.current().nodeCount() == 1u + rootChildNodes.size(),
          "13.7 direct children represented");

    std::vector<WorkIdentity> surfaceChildIds;
    for (const ProgressiveNode& child : rootChildNodes) {
        surfaceChildIds.push_back(child.identity);
        const BoundingCube childCube(child.record.cubeMin,
                                     child.record.cubeSize);
        check(scheduler.insertCandidate(makeSchedulerCandidate(
                  child.identity, childCube, !child.record.sourceLeaf,
                  WorkClass::Node, true, rootId)) == SchedulerStatus::Ok,
              "13.7 insert exact child candidate");
    }
    check(controller.current().version() == v1,
          "13.7 scheduler insertion does not mutate representation");

    const FrameScheduleResult budgetFrame =
        scheduler.beginFrame(snapshot, FrameBudget(4u, 0u, 1u, 4u));
    check(budgetFrame.selectedItemCount() == 1u &&
              budgetFrame.deferredItems() ==
                  static_cast<std::uint64_t>(surfaceChildIds.size() - 1u),
          "13.7 budget-limited child selection leaves deferred work");
    const WorkIdentity firstSelected =
        budgetFrame.selected().front().identity();
    check(controller.current().version() == v1,
          "13.7 selection does not publish representation");
    check(scheduler.completeWork(firstSelected) == SchedulerStatus::Ok,
          "13.7 complete first selected child");

    const FrameScheduleResult restFrame =
        scheduler.beginFrame(snapshot, FrameBudget(0u, 0u, 8u, 16u));
    check(restFrame.selectedItemCount() == surfaceChildIds.size() - 1u,
          "13.7 deferred children resumed next frame");
    for (const WorkItem& item : restFrame.selected())
        check(item.identity() != firstSelected,
              "13.7 no duplicate dispatch across frames");
    check(controller.current().version() == v1 &&
              controller.state() == ProgressiveRepresentationState::Published,
          "13.7 child selection/completion does not alter representation");
    // Leave one selected to verify no automatic duplicate dispatch, then
    // explicitly resume it; complete all others.
    const WorkIdentity selectedToResume =
        restFrame.selected().back().identity();
    for (const WorkItem& item : restFrame.selected()) {
        if (item.identity() != selectedToResume)
            check(scheduler.completeWork(item.identity()) ==
                      SchedulerStatus::Ok,
                  "13.7 complete selected child");
    }
    const FrameScheduleResult noDup =
        scheduler.beginFrame(snapshot, FrameBudget(0u, 0u, 8u, 16u));
    check(noDup.selectedItemCount() == 0u,
          "13.7 selected work not automatically re-dispatched");
    check(scheduler.resumeWork(selectedToResume) == SchedulerStatus::Ok,
          "13.7 explicit resume selected child");
    const FrameScheduleResult resumed =
        scheduler.beginFrame(snapshot, FrameBudget(8u, 0u, 8u, 16u));
    check(resumed.selectedItemCount() == 1u &&
              resumed.selected().front().identity() == selectedToResume,
          "13.7 resumed work selected once after re-evaluation");
    check(scheduler.completeWork(selectedToResume) == SchedulerStatus::Ok,
          "13.7 complete resumed child");

    // Cancellation leaves parent valid; resume after cancellation works.
    const WorkIdentity child4Id = childIdentitiesFor(rootId)[4];
    const OctreeNode* child4Node = findFixtureNode(*fixture.tree, {4});
    const BoundingCube child4Cube = rootCube.getChild(4);
    const std::array<WorkIdentity, 8> grandchildIds =
        childIdentitiesFor(child4Id);
    ProgressiveChildGroup child4Group;
    std::vector<ProgressiveNode> grandchildNodes;
    check(ProgressiveOctreeCapture::captureDirectChildren(
              *fixture.tree, *child4Node, child4Cube, child4Id,
              grandchildIds, source, child4Group, grandchildNodes) ==
              ProgressiveStatus::Ok,
          "13.7 capture child4 grandchildren");
    check(controller.stageRefinement(child4Id, child4Group, grandchildNodes,
                                     source) == ProgressiveStatus::Ok,
          "13.7 stage child4 grandchildren");
    check(controller.evaluateEligibility(source) == ProgressiveStatus::Ok,
          "13.7 child4 eligible");
    const ProgressiveNodeSet beforeCancel = controller.current();
    check(controller.cancelStaged() == ProgressiveStatus::Ok,
          "13.7 cancel staged child4 candidate");
    check(controller.current().sameContent(beforeCancel) &&
              controller.current().version() == v1,
          "13.7 cancellation preserves valid parent representation");

    // Insert a fresh grandchild candidate to exercise scheduler cancellation/
    // resume without touching representation.
    const ProgressiveNode* gc0 = nullptr;
    for (const ProgressiveNode& node : grandchildNodes) {
        if (node.identity.mortonCode().depth() == 2u) {
            gc0 = &node;
            break;
        }
    }
    check(gc0 != nullptr, "13.7 grandchild record available");
    if (gc0) {
        check(scheduler.insertCandidate(makeSchedulerCandidate(
                  gc0->identity,
                  BoundingCube(gc0->record.cubeMin, gc0->record.cubeSize),
                  false, WorkClass::Node, true, child4Id)) ==
                  SchedulerStatus::Ok,
              "13.7 insert grandchild candidate");
        const FrameScheduleResult gcSelect =
            scheduler.beginFrame(snapshot, FrameBudget(4u, 0u, 2u, 8u));
        check(gcSelect.selectedItemCount() == 1u &&
                  gcSelect.selected().front().identity() == gc0->identity,
              "13.7 grandchild selected");
        check(scheduler.cancelWork(gc0->identity) == SchedulerStatus::Ok,
              "13.7 cancel selected grandchild work");
        check(controller.current().version() == v1 &&
                  controller.current().findNode(rootId) != nullptr &&
                  controller.current().findChildGroup(rootId) != nullptr,
              "13.7 Task C cancel leaves parent valid");
        check(scheduler.resumeWork(gc0->identity) == SchedulerStatus::Ok,
              "13.7 resume cancelled grandchild");
        const FrameScheduleResult gcResume =
            scheduler.beginFrame(snapshot, FrameBudget(4u, 0u, 2u, 8u));
        check(gcResume.selectedItemCount() == 1u &&
                  gcResume.selected().front().identity() == gc0->identity,
              "13.7 resumed grandchild selected without duplicate");
        check(scheduler.completeWork(gc0->identity) == SchedulerStatus::Ok,
              "13.7 complete resumed grandchild");
    }

    // Snapshot/source change invalidates incompatible staged child4 result.
    check(controller.stageRefinement(child4Id, child4Group, grandchildNodes,
                                     source) == ProgressiveStatus::Ok,
          "13.7 restage child4 before snapshot change");
    check(controller.evaluateEligibility(source) == ProgressiveStatus::Ok,
          "13.7 child4 eligible before snapshot change");
    ProgressiveSourceIdentity source2 = source;
    source2.sourceSnapshotId += 1u;
    check(controller.setSourceIdentity(source2) ==
              ProgressiveStatus::StaleSource,
          "13.7 snapshot/source change invalidates staged result");
    check(controller.current().version() == v1 &&
              controller.state() == ProgressiveRepresentationState::Rejected,
          "13.7 snapshot invalidation preserves valid representation");
    const CameraPrioritySnapshot snapshot2 = makeTaskBSnapshot(501u);
    const FrameScheduleResult snapshotFrame =
        scheduler.beginFrame(snapshot2, FrameBudget(0u, 0u, 4u, 8u));
    check(snapshotFrame.status() == SchedulerStatus::Ok,
          "13.7 scheduler new snapshot frame ok");
    ProgressiveNodeSet freshSnapshotBase;
    check(ProgressiveNodeSet::create(
              source2, beforeCancel.roots(), beforeCancel.nodes(),
              beforeCancel.childGroups(), freshSnapshotBase) ==
              ProgressiveStatus::Ok &&
              controller.installFreshBase(freshSnapshotBase, source2) ==
                  ProgressiveStatus::Ok,
          "13.7 fresh snapshot source base installed");
    check(controller.stageRefinement(child4Id, child4Group, grandchildNodes,
                                     source2) == ProgressiveStatus::Ok &&
              controller.evaluateEligibility(source2) ==
                  ProgressiveStatus::Ok &&
              controller.commit(source2) == ProgressiveStatus::Ok,
          "13.7 fresh source generation child4 refinement accepted");
    check(controller.state() == ProgressiveRepresentationState::Published &&
              controller.current().findChildGroup(child4Id) != nullptr &&
              controller.current().findNode(rootId) != nullptr,
          "13.7 refined child4 keeps root parent");
    const ProgressiveVersion v2 = controller.current().version();

    // Task C generation invalidation rejects stale tokens; representation
    // remains immutable/valid.
    const std::uint64_t oldGeneration = scheduler.generation();
    scheduler.invalidateGeneration();
    check(scheduler.insertCandidate(makeSchedulerCandidate(
              rootId, rootCube, true, WorkClass::Root), oldGeneration) ==
              SchedulerStatus::StaleGeneration,
          "13.7 stale Task C generation insert rejected");
    check(scheduler.completeWork(rootId, oldGeneration) ==
              SchedulerStatus::StaleGeneration,
          "13.7 stale Task C generation complete rejected");
    check(scheduler.beginFrame(snapshot2, FrameBudget::unlimited(),
                               oldGeneration).status() ==
              SchedulerStatus::StaleGeneration,
          "13.7 stale Task C generation frame rejected");
    check(controller.current().version() == v2 &&
              controller.current().validate() == ProgressiveStatus::Ok,
          "13.7 old representation valid after Task C generation change");
    check(scheduler.insertCandidate(makeSchedulerCandidate(
              rootId, rootCube, true, WorkClass::Root),
              scheduler.generation()) == SchedulerStatus::Ok,
          "13.7 new generation token accepted");
    const FrameScheduleResult newGenFrame =
        scheduler.beginFrame(snapshot2, FrameBudget(4u, 2u, 2u, 8u),
                             scheduler.generation());
    check(newGenFrame.status() == SchedulerStatus::Ok &&
              newGenFrame.selectedItemCount() == 1u,
          "13.7 new generation frame selects work");

    const std::string replayA = runTaskCReplay();
    const std::string replayB = runTaskCReplay();
    check(!replayA.empty() && replayA == replayB,
          "13.7 deterministic Task C replay sequence identical");
}

void testTableBridgeAndParity() {
    const ProgressiveSourceIdentity source{6u, 2u, 2u, 5u};
    const BoundingCube rootCube(glm::vec3(0.0f), 8.0f);
    const WorkIdentity rootId = makeId({}, 0u, 1u);
    const ProgressiveNodeSet coarse = makeRootSet(source, 0, 0u, rootCube,
                                                  rootId);
    OctreeRaymarchTable coarseTable;
    check(ProgressiveTableBuilder::build(coarse, 1u, 1u, coarseTable) ==
              ProgressiveStatus::Ok,
          "13.8 coarse table build ok");
    if (!coarseTable.nodes.empty() && !coarseTable.layerRoots.empty()) {
        check(coarseTable.nodes.size() == 1u &&
                  coarseTable.layerRoots.size() == 1u,
              "13.8 coarse table size");
        check((static_cast<std::uint32_t>(coarseTable.nodes[0].meta.w) &
               OctreeRaymarchTable::FLAG_LEAF) != 0u,
              "13.8 coarse non-leaf source represented as leaf fallback");
        check(coarseTable.layerRoots[0].nodeIndex == 0u &&
                  coarseTable.layerRoots[0].layerId == 0 &&
                  coarseTable.layerRoots[0].kind == 0u,
              "13.8 coarse root metadata");
        check(coarseTable.layerRoots[0].surfaceMin ==
                      glm::vec4(rootCube.getMin(), 0.0f) &&
                  coarseTable.layerRoots[0].surfaceMax ==
                      glm::vec4(rootCube.getMax(), 0.0f),
              "13.8 coarse root fallback AABB root cube");
        check(coarseTable.version != 0u, "13.8 table version deterministic");
        const uint64_t version1 = coarseTable.version;
        OctreeRaymarchTable coarseTable2;
        check(ProgressiveTableBuilder::build(coarse, 1u, 1u, coarseTable2) ==
                  ProgressiveStatus::Ok &&
                  coarseTable2.version == version1 &&
                  coarseTable2.nodes.size() == 1u,
              "13.8 repeated coarse table deterministic");
    } else {
        check(false, "13.8 coarse table empty");
    }

    OctreeRaymarchTable capOut;
    capOut.version = 99u;
    capOut.nodes.push_back(OctreeRaymarchNode{});
    const std::size_t beforeNodes = capOut.nodes.size();
    check(ProgressiveTableBuilder::build(coarse, 0u, 1u, capOut) ==
              ProgressiveStatus::NodeCapExceeded &&
              capOut.nodes.size() == beforeNodes && capOut.version == 99u,
          "13.8 node cap explicit failure output untouched");
    check(ProgressiveTableBuilder::build(coarse, 10u, 0u, capOut) ==
              ProgressiveStatus::RootCapExceeded &&
              capOut.nodes.size() == beforeNodes,
          "13.8 root cap explicit failure output untouched");

    // Refined all-surface 8 child group: masks, child base, exact records.
    const ProgressiveNode rootNode = coarse.nodes().front();
    GroupPlan surfacePlan = makeGroupPlan(rootNode, allReadiness(
        RefinementReadiness::ExactSurface), 60, 1);
    ProgressiveNodeSet refined;
    check(ProgressiveNodeSet::expandParentChildren(
              coarse, rootId, surfacePlan.group, surfacePlan.childRecords,
              refined) == ProgressiveStatus::Ok,
          "13.8 refined set expand ok");
    OctreeRaymarchTable refinedTable;
    check(ProgressiveTableBuilder::build(refined, 9u, 1u, refinedTable) ==
              ProgressiveStatus::Ok,
          "13.8 refined table exact cap ok");
    check(ProgressiveTableBuilder::build(refined, 8u, 1u, capOut) ==
              ProgressiveStatus::NodeCapExceeded,
          "13.8 refined table cap failure no silent drop");
    if (refinedTable.nodes.size() == 9u &&
        refinedTable.layerRoots.size() == 1u) {
        const OctreeRaymarchNode& rootRecord = refinedTable.nodes[0];
        const std::uint32_t flags =
            static_cast<std::uint32_t>(rootRecord.meta.w);
        check((flags & OctreeRaymarchTable::FLAG_LEAF) == 0u,
              "13.8 refined parent not leaf");
        check(static_cast<std::uint32_t>(rootRecord.hsv1.w + 0.5f) == 0xFFu,
              "13.8 refined parent child mask all slots");
        check(rootRecord.meta.y == 1,
              "13.8 refined child base first child index");
        check(((flags >> OctreeRaymarchTable::PRUNED_CHILD_SHIFT) & 0xFFu) ==
                  0u,
              "13.8 refined no pruned bits");
        for (int slot = 0; slot < 8; ++slot) {
            const OctreeRaymarchNode& child =
                refinedTable.nodes[static_cast<std::size_t>(1 + slot)];
            const ProgressiveNode& expected =
                surfacePlan.childRecords[static_cast<std::size_t>(slot)];
            check(static_cast<std::uint32_t>(child.meta.w) &
                      OctreeRaymarchTable::FLAG_LEAF,
                  "13.8 refined child leaf");
            check(child.cubeMinSize ==
                      glm::vec4(expected.record.cubeMin,
                                expected.record.cubeSize),
                  "13.8 refined child cube exact");
            check(child.meta.x == static_cast<std::int32_t>(expected.record.lod) &&
                      child.meta.z == expected.record.brushIndex,
                  "13.8 refined child metadata exact");
            check(child.hsv0 == glm::vec4(expected.record.hsv,
                                          static_cast<float>(
                                              expected.record.textureType)),
                  "13.8 refined child material exact");
        }
        check(refinedTable.layerRoots[0].surfaceMin ==
                      glm::vec4(glm::min(rootCube.getMin(), rootCube.getMin()),
                                0.0f) &&
                  refinedTable.layerRoots[0].surfaceMax ==
                      glm::vec4(rootCube.getMax(), 0.0f),
              "13.8 refined root AABB union children equals cube");
    } else {
        check(false, "13.8 refined table shape");
    }

    // Non-surface group encodes exact Empty/Solid types and no stored children.
    GroupPlan nonSurfacePlan = makeGroupPlan(rootNode, nonSurfaceReadiness(),
                                             70);
    ProgressiveNodeSet nonSurfaceSet;
    check(ProgressiveNodeSet::expandParentChildren(
              coarse, rootId, nonSurfacePlan.group,
              nonSurfacePlan.childRecords, nonSurfaceSet) ==
              ProgressiveStatus::Ok,
          "13.8 non-surface set expand");
    OctreeRaymarchTable nonSurfaceTable;
    check(ProgressiveTableBuilder::build(nonSurfaceSet, 1u, 1u,
                                         nonSurfaceTable) ==
              ProgressiveStatus::Ok,
          "13.8 non-surface table build");
    if (nonSurfaceTable.nodes.size() == 1u) {
        const OctreeRaymarchNode& n = nonSurfaceTable.nodes[0];
        const std::uint32_t flags = static_cast<std::uint32_t>(n.meta.w);
        check(static_cast<std::uint32_t>(n.hsv1.w + 0.5f) == 0u,
              "13.8 non-surface no stored child mask");
        check(((flags >> OctreeRaymarchTable::PRUNED_CHILD_SHIFT) & 0xFFu) ==
                  0u,
              "13.8 non-surface no pruned bits");
        bool typesOk = true;
        for (int slot = 0; slot < 8; ++slot) {
            const std::uint32_t code =
                (flags >> (OctreeRaymarchTable::CHILD_TYPE_SHIFT + slot * 2)) &
                3u;
            const std::uint32_t expected = (slot % 2 == 0) ? 0u : 2u;
            if (code != expected) typesOk = false;
        }
        check(typesOk, "13.8 non-surface child type codes Empty/Solid");
    } else {
        check(false, "13.8 non-surface table node count");
    }

    // Full actual fixture converged parity against baseline full builder.
    auto fixtures = makeFixtureTrees();
    const ProgressiveSourceIdentity fixtureSource =
        fixtureSourceIdentity(fixtures);
    ProgressiveNodeSet converged;
    ProgressiveRepresentationController convergedController;
    check(buildConvergedFixtureNodeSet(fixtures, fixtureSource, converged,
                                       convergedController),
          "13.8 converged fixture node set built");
    check(converged.initialized() && converged.validate() ==
              ProgressiveStatus::Ok,
          "13.8 converged node set valid");
    check(converged.nodeCount() == 14u && converged.rootCount() == 2u &&
              converged.childGroupCount() == 4u,
          "13.8 converged fixture node/root/group counts");
    OctreeRaymarchTable progressiveTable;
    check(ProgressiveTableBuilder::build(converged, 64u, 4u,
                                         progressiveTable) ==
              ProgressiveStatus::Ok,
          "13.8 progressive fixture table build");
    std::vector<BaselineLayerSpec> baselineLayers;
    for (const auto& fixture : fixtures) {
        baselineLayers.push_back(BaselineLayerSpec{
            fixture->layerId, fixture->rendererKind, fixture->tree.get()});
    }
    OctreeRaymarchTable baselineTable;
    check(buildBaselineFullTable(baselineLayers, 64u, baselineTable),
          "13.8 baseline full table built");
    const ProgressiveTableParityResult parity =
        ProgressiveTableParity::compare(progressiveTable, baselineTable);
    check(parity.structureValid, "13.8 parity structure valid");
    check(parity.equal && parity.mismatchedNodes == 0u &&
              parity.mismatchedRoots == 0u && parity.brushMetadataEqual,
          "13.8 converged progressive parity equals full baseline");
    check(progressiveTable.layerRoots.size() == 2u &&
              progressiveTable.layerRoots[0].layerId == 0 &&
              progressiveTable.layerRoots[0].kind == 0u &&
              progressiveTable.layerRoots[1].layerId == 1 &&
              progressiveTable.layerRoots[1].kind == 1u,
          "13.8 multiple solid/water roots metadata");
    check(progressiveTable.nodes.size() == 14u &&
              baselineTable.nodes.size() == 14u,
          "13.8 converged table node count");
    std::vector<BaselineLayerSpec> reversedLayers = baselineLayers;
    std::reverse(reversedLayers.begin(), reversedLayers.end());
    OctreeRaymarchTable reversedBaseline;
    check(buildBaselineFullTable(reversedLayers, 64u, reversedBaseline),
          "13.8 reversed-order baseline built");
    const ProgressiveTableParityResult reverseParity =
        ProgressiveTableParity::compare(progressiveTable, reversedBaseline);
    check(reverseParity.equal &&
              reverseParity.mismatchedNodes == 0u &&
              reverseParity.mismatchedRoots == 0u,
          "13.8 normalized parity handles layer/node addressing order");

    // Intermediate coarse representation of fixture layer 0 only: valid
    // fallback table not equal full table, then converged equals.
    ProgressiveNodeSet coarseFixtureSet;
    check(ProgressiveOctreeCapture::captureInitialNodeSet(
              *fixtures[0]->tree, fixtures[0]->layerId,
              fixtures[0]->rendererKind, fixtures[0]->rootIdentity,
              fixtureSource, coarseFixtureSet) == ProgressiveStatus::Ok,
          "13.8 capture coarse fixture root");
    OctreeRaymarchTable coarseFixtureTable;
    check(ProgressiveTableBuilder::build(coarseFixtureSet, 1u, 1u,
                                         coarseFixtureTable) ==
              ProgressiveStatus::Ok,
          "13.8 coarse fixture table build");
    if (!coarseFixtureTable.nodes.empty()) {
        check((static_cast<std::uint32_t>(
                   coarseFixtureTable.nodes[0].meta.w) &
               OctreeRaymarchTable::FLAG_LEAF) != 0u,
              "13.8 intermediate coarse fixture fallback leaf");
        check(coarseFixtureTable.layerRoots[0].surfaceMin ==
                      glm::vec4(fixtures[0]->rootCube.getMin(), 0.0f),
              "13.8 intermediate coarse root AABB fallback");
    }
    ProgressiveTableParityResult coarseVsFull =
        ProgressiveTableParity::compare(coarseFixtureTable,
                                        baselineTable);
    check(!coarseVsFull.equal,
          "13.8 intermediate coarse differs from full refined table");

    // Shuffled insertion into create yields identical version/table.
    std::vector<ProgressiveLayerRoot> shuffledRoots = converged.roots();
    std::vector<ProgressiveNode> shuffledNodes = converged.nodes();
    std::vector<ProgressiveChildGroup> shuffledGroups =
        converged.childGroups();
    std::reverse(shuffledRoots.begin(), shuffledRoots.end());
    std::reverse(shuffledNodes.begin(), shuffledNodes.end());
    std::reverse(shuffledGroups.begin(), shuffledGroups.end());
    ProgressiveNodeSet shuffled;
    check(ProgressiveNodeSet::create(fixtureSource, shuffledRoots,
                                     shuffledNodes, shuffledGroups,
                                     shuffled) == ProgressiveStatus::Ok,
          "13.8 shuffled converged create ok");
    check(shuffled.version() == converged.version() &&
              shuffled.sameContent(converged),
          "13.8 shuffled converged same content/version");
    OctreeRaymarchTable shuffledTable;
    check(ProgressiveTableBuilder::build(shuffled, 64u, 4u, shuffledTable) ==
              ProgressiveStatus::Ok &&
              octreeRaymarchTableHash(shuffledTable) ==
                  octreeRaymarchTableHash(progressiveTable),
          "13.8 shuffled converged table identical hash");
}

void testStressAndInvariants() {
    const ProgressiveSourceIdentity source{12u, 3u, 4u, 2u};
    const BoundingCube rootCube(glm::vec3(-4.0f, 2.0f, 6.0f), 16.0f);
    const WorkIdentity rootId = makeId({}, 0u, 1u);
    const ProgressiveNodeSet initial = makeRootSet(source, 0, 0u, rootCube,
                                                   rootId);
    ProgressiveRepresentationController controller(initial, source);
    std::uint64_t rng = 0x9e3779b97f4a7c15ull;
    auto nextRandom = [&]() {
        rng ^= rng << 7;
        rng ^= rng >> 9;
        rng ^= rng << 8;
        return rng;
    };
    const std::array<RefinementReadiness, 8> completeVariants = {
        RefinementReadiness::ExactSurface,
        RefinementReadiness::ExactNonSurfaceEmpty,
        RefinementReadiness::ExactSurface,
        RefinementReadiness::ExactNonSurfaceSolid,
        RefinementReadiness::ExactSurface,
        RefinementReadiness::KnownUnavailableSurface,
        RefinementReadiness::ExactSurface,
        RefinementReadiness::ExactNonSurfaceEmpty};
    for (int step = 0; step < 60; ++step) {
        const ProgressiveNodeSet before = controller.current();
        const ProgressiveVersion beforeVersion = before.version();
        const bool hadValid = controller.hasValidRepresentation();
        const std::uint64_t op = nextRandom() % 10u;

        // Pick a deterministic expandable parent from current valid set.
        const ProgressiveNode* chosen = nullptr;
        for (const ProgressiveNode& node : controller.current().nodes()) {
            if (!node.record.sourceLeaf &&
                node.identity.mortonCode().depth() < 4u &&
                controller.current().findChildGroup(node.identity) == nullptr) {
                if ((nextRandom() % 3u) == 0u || !chosen) chosen = &node;
            }
        }
        if (op < 2u) {
            if (hadValid && chosen) {
                check(controller.markDetailWanted(chosen->identity) ==
                          ProgressiveStatus::Ok,
                      "13.9 stress detail wanted");
            }
        } else if (chosen != nullptr) {
            std::array<RefinementReadiness, 8> readiness = completeVariants;
            std::uint64_t salt =
                nextRandom() % 100000u + static_cast<std::uint64_t>(step * 17);
            int variant = static_cast<int>(op);
            if (variant == 2) {
                readiness[static_cast<std::size_t>(nextRandom() % 8u)] =
                    RefinementReadiness::Loading;
            } else if (variant == 3) {
                readiness[static_cast<std::size_t>(nextRandom() % 8u)] =
                    RefinementReadiness::Unknown;
            } else if (variant == 4) {
                readiness[static_cast<std::size_t>(nextRandom() % 8u)] =
                    RefinementReadiness::StaleSource;
            } else if (variant == 5) {
                for (std::size_t i = 0; i < 8; ++i) {
                    if ((nextRandom() & 1u) == 0u)
                        readiness[i] = RefinementReadiness::ExactNonSurfaceSolid;
                    else
                        readiness[i] = RefinementReadiness::ExactNonSurfaceEmpty;
                }
            }
            GroupPlan plan = makeGroupPlan(
                *chosen, readiness, static_cast<int>(salt % 1000u), 4);
            if (variant == 6) {
                // Intentional invalid bounds payload.
                if (!plan.childRecords.empty())
                    plan.childRecords[0].record.cubeMin.x += 0.125f;
            }
            const ProgressiveStatus stageStatus =
                controller.stageRefinement(chosen->identity, plan.group,
                                           plan.childRecords, source);
            const bool validExpected = variant == 0 || variant == 1 ||
                                       variant == 5 || variant == 7 ||
                                       variant == 8 || variant == 9;
            if (validExpected) {
                check(stageStatus == ProgressiveStatus::Ok,
                      "13.9 stress valid stage");
                if (stageStatus == ProgressiveStatus::Ok) {
                    const std::uint64_t action = op % 4u;
                    if (action == 0u) {
                        check(controller.evaluateEligibility(source) ==
                                  ProgressiveStatus::Ok &&
                                  controller.commit(source) ==
                                      ProgressiveStatus::Ok,
                              "13.9 stress commit");
                        check(controller.current().validate() ==
                                  ProgressiveStatus::Ok &&
                                  controller.hasValidRepresentation(),
                              "13.9 stress committed valid");
                        check(controller.findRetired(beforeVersion) !=
                                  nullptr,
                              "13.9 stress prior snapshot retained");
                    } else if (action == 1u) {
                        check(controller.cancelStaged() ==
                                  ProgressiveStatus::Ok &&
                                  controller.current().sameContent(before) &&
                                  controller.current().version() ==
                                      beforeVersion,
                              "13.9 stress cancel preserves current");
                    } else if (action == 2u) {
                        check(controller.rejectStaged() ==
                                  ProgressiveStatus::Ok &&
                                  controller.current().sameContent(before) &&
                                  controller.current().version() ==
                                      beforeVersion,
                              "13.9 stress reject preserves current");
                    } else {
                        check(controller.evaluateEligibility(source) ==
                                  ProgressiveStatus::Ok,
                              "13.9 stress eligible");
                        ProgressiveSourceIdentity changed = source;
                        changed.sourceRevision += 1u;
                        check(controller.commit(changed) ==
                                  ProgressiveStatus::StaleSource &&
                                  controller.current().sameContent(before) &&
                                  controller.hasValidRepresentation(),
                              "13.9 stress stale commit preserves current");
                        controller.setSourceIdentity(source);
                    }
                }
            } else {
                const bool loadingOrUnknown =
                    variant == 2 || variant == 3;
                check(stageStatus ==
                          (loadingOrUnknown
                               ? ProgressiveStatus::IncompleteChildGroup
                               : (variant == 4
                                      ? ProgressiveStatus::StaleChildSource
                                      : ProgressiveStatus::InvalidChildBounds)),
                      "13.9 stress invalid stage status");
                check(controller.current().sameContent(before) &&
                          controller.current().version() == beforeVersion &&
                          controller.hasValidRepresentation(),
                      "13.9 stress rejection preserves last valid");
            }
        }
        check(controller.hasValidRepresentation() &&
                  controller.current().validate() == ProgressiveStatus::Ok &&
                  controller.current().verifyVersion(),
              "13.9 stress invariant after every op");
        if (step % 10 == 0) {
            OctreeRaymarchTable table;
            const ProgressiveStatus buildStatus =
                ProgressiveTableBuilder::build(controller.current(),
                                               controller.current().nodeCount(),
                                               1u, table);
            check(buildStatus == ProgressiveStatus::Ok &&
                      table.nodes.size() ==
                          controller.current().nodeCount(),
                  "13.9 stress table build at current valid state");
        }
    }
    for (const ProgressiveNodeSet& retired : controller.retiredSnapshots())
        check(retired.validate() == ProgressiveStatus::Ok &&
                  retired.verifyVersion(),
              "13.9 stress all retired valid");
    // Deterministic replay of a small expansion sequence yields same versions.
    auto runFixed = [&]() {
        ProgressiveRepresentationController c(initial, source);
        GroupPlan plan = makeGroupPlan(initial.nodes().front(),
                                       allReadiness(
                                           RefinementReadiness::ExactSurface),
                                       123, 2);
        if (c.stageRefinement(rootId, plan.group, plan.childRecords, source) ==
                ProgressiveStatus::Ok &&
            c.evaluateEligibility(source) == ProgressiveStatus::Ok)
            (void)c.commit(source);
        return c.current().version();
    };
    check(runFixed() == runFixed(),
          "13.9 fixed refinement replay deterministic version");
}

}  // namespace

int main() {
    testLifecycle();
    testSpatialValidation();
    testReadinessAndFallback();
    testAtomicityAndPayload();
    testStaleSourceAndVersion();
    testTaskCIntegration();
    testTableBridgeAndParity();
    testStressAndInvariants();
    std::printf("progressive_lod_refinement_test: %d checks, %d failures, %s\n",
                checks, failures, failures == 0 ? "PASS" : "FAIL");
    return failures == 0 ? 0 : 1;
}
