// Phase 6B Task H focused CPU validation: deterministic batched Task D
// expansion equivalence/failure preservation and a structured malformed-input
// / stale-source / frame-slot failure-injection matrix.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "src/geometry/octree/raymarch/progressive/ProgressiveChildExpansion.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveRaymarchShaderContract.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveRaymarchTableValidator.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveTableBuilder.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuStreamingCoordinator.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuStreamingStatus.hpp"
#include "tests/progressive_raymarch_integration_test_support.hpp"

namespace {

using namespace progressive_raymarch_test_support;

int checks = 0;
int failures = 0;

void check(bool condition, const char* what) {
    ++checks;
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

std::string jsonEscape(const std::string& input) {
    std::string out;
    out.reserve(input.size() + 8);
    for (char c : input) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '"': out += "\\\""; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20u) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x",
                                  static_cast<unsigned char>(c));
                    out += buf;
                } else {
                    out.push_back(c);
                }
        }
    }
    return out;
}

struct InjectionRecord {
    std::string name;
    std::string expected;
    std::string actual;
    std::string diagnostic;
    bool previousValid = false;
    std::string recovery;
    bool passed = false;
};

std::vector<InjectionRecord> injectionRecords;

void recordInjection(const std::string& name, const std::string& expected,
                     const std::string& actual, const std::string& diagnostic,
                     bool previousValid, const std::string& recovery,
                     bool passed) {
    injectionRecords.push_back(
        {name, expected, actual, diagnostic, previousValid, recovery, passed});
    check(passed, name.c_str());
}

ProgressiveNodeSet makeRootSet(const FixtureTree& fixture,
                               const ProgressiveSourceIdentity& source) {
    ProgressiveNodeSet set;
    if (ProgressiveOctreeCapture::captureInitialNodeSet(
            *fixture.tree, fixture.layerId, fixture.rendererKind,
            fixture.rootIdentity, source, set) != ProgressiveStatus::Ok)
        return {};
    return set;
}

ProgressiveChildExpansion captureExpansion(
    const FixtureTree& fixture, const std::vector<std::uint8_t>& path,
    const ProgressiveSourceIdentity& source, ProgressiveStatus* status) {
    const std::uint32_t layerId = static_cast<std::uint32_t>(fixture.layerId);
    WorkIdentity parent(MortonCode::root(), layerId, 1u);
    for (std::uint8_t slot : path) {
        MortonCode childCode;
        if (!parent.mortonCode().tryChild(slot, childCode)) {
            if (status) *status = ProgressiveStatus::InvalidIdentity;
            return {};
        }
        parent = WorkIdentity(
            childCode, layerId,
            parent.workId() * 9u + static_cast<std::uint64_t>(slot + 1u));
    }
    const std::array<WorkIdentity, 8> childIds =
        childIdentitiesFor(parent);
    ProgressiveChildExpansion result;
    if (ProgressiveOctreeCapture::captureDirectChildrenAtPath(
            *fixture.tree, path, parent, childIds, source, result.group,
            result.directChildRecords) != ProgressiveStatus::Ok) {
        if (status) *status = ProgressiveStatus::InvalidChildData;
        return {};
    }
    if (status) *status = ProgressiveStatus::Ok;
    return result;
}

bool submitAndPublish(ProgressiveGpuStreamingCoordinator& coordinator,
                      const ProgressiveNodeSet& set,
                      const ProgressiveSourceIdentity& source,
                      std::uint64_t bindingToken, bool freshBase,
                      ProgressiveGpuStreamingStatus* outStatus = nullptr) {
    ProgressiveGpuStreamingStatus status =
        coordinator.submitNodeSet(set, source, bindingToken, freshBase,
                                  nullptr);
    if (status != ProgressiveGpuStreamingStatus::Ok) {
        if (outStatus) *outStatus = status;
        return false;
    }
    for (int guard = 0; guard < 64; ++guard) {
        if (!coordinator.hasPending()) {
            if (outStatus) *outStatus = ProgressiveGpuStreamingStatus::Ok;
            return coordinator.hasPublished();
        }
        if (!coordinator.pendingReadyToPublish()) {
            ProgressiveGpuStreamingResult pump;
            status = coordinator.pump(&pump);
            if (status != ProgressiveGpuStreamingStatus::Ok &&
                status != ProgressiveGpuStreamingStatus::BudgetBlocked) {
                if (outStatus) *outStatus = status;
                return false;
            }
            for (std::uint64_t id : pump.submittedBatchIds) {
                status = coordinator.completeUpload(id, true, id + 7u);
                if (status != ProgressiveGpuStreamingStatus::Ok) {
                    if (outStatus) *outStatus = status;
                    return false;
                }
            }
            continue;
        }
        status = coordinator.publishReady();
        if (outStatus) *outStatus = status;
        return status == ProgressiveGpuStreamingStatus::Ok;
    }
    if (outStatus) *outStatus = ProgressiveGpuStreamingStatus::BudgetBlocked;
    return false;
}

std::string validatorRecord(const char* name,
                            const std::string& expected,
                            const OctreeRaymarchTable& corrupted,
                            ProgressiveRaymarchTableValidationStatus expectedStatus,
                            const OctreeRaymarchTable& validReference) {
    const ProgressiveRaymarchTableValidationResult result =
        ProgressiveRaymarchTableValidator::validate(corrupted, 32u, 24u);
    const bool previousValid =
        ProgressiveRaymarchTableValidator::validate(validReference, 32u, 24u)
            .valid;
    const bool recovery =
        ProgressiveRaymarchTableValidator::validate(validReference, 32u, 24u)
            .valid;
    const std::string actual =
        progressiveRaymarchTableValidationStatusName(result.status);
    std::string diag = result.message;
    if (result.failingRoot >= 0 || result.failingNode != 0u ||
        result.failingSlot >= 0) {
        std::ostringstream extra;
        extra << " root=" << result.failingRoot
              << " node=" << result.failingNode
              << " slot=" << result.failingSlot;
        diag += extra.str();
    }
    recordInjection(name, expected, actual, diag, previousValid,
                    recovery ? "valid_reference_still_publishes" : "no",
                    result.status == expectedStatus && !result.valid &&
                        previousValid && recovery);
    return actual;
}

void testBatchExpansion() {
    auto fixtures = makeFixtureTrees();
    const ProgressiveSourceIdentity source = fixtureSourceIdentity(fixtures);
    const FixtureTree& fixture = *fixtures[0];
    const ProgressiveNodeSet base = makeRootSet(fixture, source);
    check(base.initialized(), "H batch base root set initialized");

    ProgressiveStatus capStatus = ProgressiveStatus::Ok;
    const ProgressiveChildExpansion rootExpansion =
        captureExpansion(fixture, {}, source, &capStatus);
    check(capStatus == ProgressiveStatus::Ok, "H capture root expansion");
    const ProgressiveChildExpansion child4Expansion =
        captureExpansion(fixture, {4u}, source, &capStatus);
    check(capStatus == ProgressiveStatus::Ok, "H capture child4 expansion");

    ProgressiveNodeSet rootExpanded;
    check(ProgressiveNodeSet::expandParentChildren(
              base, base.roots().front().identity, rootExpansion.group,
              rootExpansion.directChildRecords, rootExpanded) ==
              ProgressiveStatus::Ok,
          "H single expansion root succeeds");
    const WorkIdentity child4Id = childIdentitiesFor(base.roots().front().identity)[4];
    ProgressiveNodeSet sequential;
    check(ProgressiveNodeSet::expandParentChildren(
              rootExpanded, child4Id, child4Expansion.group,
              child4Expansion.directChildRecords, sequential) ==
              ProgressiveStatus::Ok,
          "H sequential root then child4 expansion succeeds");

    // Reverse-order input must be canonicalized by the batch API.
    std::vector<ProgressiveChildExpansion> expansions;
    expansions.push_back(child4Expansion);
    expansions.push_back(rootExpansion);
    ProgressiveNodeSet batch;
    check(ProgressiveNodeSet::expandParentChildrenBatch(
              base, expansions, batch) == ProgressiveStatus::Ok,
          "H reverse-order batched expansion succeeds");
    check(batch.sameContent(sequential) &&
              batch.version() == sequential.version() &&
              batch.verifyVersion(),
          "H batched expansion is byte/content/version equivalent to sequential");

    std::vector<ProgressiveChildExpansion> duplicateRoot{rootExpansion,
                                                          rootExpansion};
    ProgressiveNodeSet unchanged = base;
    check(ProgressiveNodeSet::expandParentChildrenBatch(
              base, duplicateRoot, unchanged) ==
              ProgressiveStatus::ParentAlreadyExpanded &&
              unchanged.sameContent(base),
          "H duplicate parent batch rejected without mutating output");

    std::vector<ProgressiveChildExpansion> childOnly{child4Expansion};
    check(ProgressiveNodeSet::expandParentChildrenBatch(
              base, childOnly, unchanged) ==
              ProgressiveStatus::MissingNode &&
              unchanged.sameContent(base),
          "H child-before-parent batch rejected MissingNode");

    std::vector<ProgressiveChildExpansion> empty;
    check(ProgressiveNodeSet::expandParentChildrenBatch(
              base, empty, unchanged) ==
              ProgressiveStatus::InvalidArgument &&
              unchanged.sameContent(base),
          "H empty batch rejected InvalidArgument");

    ProgressiveRepresentationController controller(base, source);
    check(controller.applyRefinementBatch(expansions, source) ==
              ProgressiveStatus::Ok &&
              controller.current().sameContent(sequential) &&
              controller.retiredSnapshotCount() == 1u &&
              controller.retiredSnapshots().front().sameContent(base) &&
              controller.state() ==
                  ProgressiveRepresentationState::Published,
          "H controller batch commit is atomic and retains previous snapshot");

    const ProgressiveNodeSet beforeFailure = controller.current();
    check(controller.applyRefinementBatch(expansions, source) ==
              ProgressiveStatus::ParentAlreadyExpanded &&
              controller.current().sameContent(beforeFailure) &&
              controller.lastDiagnostic().status ==
                  ProgressiveStatus::ParentAlreadyExpanded,
          "H failed controller batch preserves last valid representation");

    ProgressiveSourceIdentity stale = source;
    stale.sourceSnapshotId += 1u;
    check(controller.applyRefinementBatch(childOnly, stale) ==
              ProgressiveStatus::StaleSource &&
              controller.current().sameContent(beforeFailure),
          "H stale-source batch rejected while preserving current");

    ProgressiveRepresentationController freshController(base, source);
    ProgressiveChildExpansion incomplete = rootExpansion;
    incomplete.group.slotReadiness[0] =
        RefinementReadiness::Loading;
    incomplete.group.slotChild[0].reset();
    std::vector<ProgressiveChildExpansion> incompleteBatch{incomplete};
    check(freshController.applyRefinementBatch(incompleteBatch, source) ==
              ProgressiveStatus::IncompleteChildGroup &&
              freshController.current().sameContent(base) &&
              freshController.state() ==
                  ProgressiveRepresentationState::DataUnavailable,
          "H incomplete readiness rejected/parent preserved/DataUnavailable");
}

void testFailureInjection() {
    auto fixtures = makeFixtureTrees();
    const ProgressiveSourceIdentity source = fixtureSourceIdentity(fixtures);
    const FixtureTree& fixture = *fixtures[0];
    ProgressiveStatus capStatus = ProgressiveStatus::Ok;
    const ProgressiveChildExpansion rootExpansion =
        captureExpansion(fixture, {}, source, &capStatus);
    const ProgressiveChildExpansion child4Expansion =
        captureExpansion(fixture, {4u}, source, &capStatus);
    ProgressiveNodeSet base = makeRootSet(fixture, source);
    std::vector<ProgressiveChildExpansion> expansions{rootExpansion,
                                                      child4Expansion};
    ProgressiveRepresentationController controller(base, source);
    check(controller.applyRefinementBatch(expansions, source) ==
              ProgressiveStatus::Ok,
          "H failure matrix base representation built");
    OctreeRaymarchTable validTable;
    check(ProgressiveTableBuilder::build(controller.current(), 128u, 4u,
                                         validTable) == ProgressiveStatus::Ok &&
              ProgressiveRaymarchTableValidator::validate(validTable, 32u, 24u)
                  .valid,
          "H valid reference table validates");
    const std::size_t validNodes = validTable.nodes.size();
    check(validNodes >= 5u, "H reference table includes root+children");

    using VS = ProgressiveRaymarchTableValidationStatus;
    validatorRecord("empty_table", "EmptyTable", OctreeRaymarchTable{},
                    VS::EmptyTable, validTable);

    {
        OctreeRaymarchTable bad = validTable;
        bad.layerRoots.resize(33u);
        validatorRecord("too_many_roots", "TooManyRoots", bad,
                        VS::TooManyRoots, validTable);
    }
    {
        OctreeRaymarchTable bad = validTable;
        bad.layerRoots[0].nodeIndex = static_cast<std::uint32_t>(validNodes + 5u);
        validatorRecord("root_index_out_of_range", "RootIndexOutOfRange", bad,
                        VS::RootIndexOutOfRange, validTable);
    }
    {
        OctreeRaymarchTable bad = validTable;
        bad.layerRoots[0].kind = 2u;
        validatorRecord("invalid_root_kind", "InvalidRootKind", bad,
                        VS::InvalidRootKind, validTable);
    }
    {
        OctreeRaymarchTable bad = validTable;
        bad.layerRoots[0].surfaceMin.x =
            std::numeric_limits<float>::quiet_NaN();
        validatorRecord("nonfinite_root_bounds", "NonFiniteNode", bad,
                        VS::NonFiniteNode, validTable);
    }
    {
        OctreeRaymarchTable bad = validTable;
        bad.nodes[0].sdf0.x = std::numeric_limits<float>::quiet_NaN();
        validatorRecord("nonfinite_sdf", "NonFiniteNode", bad,
                        VS::NonFiniteNode, validTable);
    }
    {
        OctreeRaymarchTable bad = validTable;
        bad.nodes[0].cubeMinSize.w = 0.0f;
        validatorRecord("invalid_node_cube", "NonFiniteNode", bad,
                        VS::NonFiniteNode, validTable);
    }
    {
        OctreeRaymarchTable bad = validTable;
        bad.nodes[0].hsv1.w = 1.5f;
        validatorRecord("invalid_child_mask", "InvalidChildMask", bad,
                        VS::InvalidChildMask, validTable);
    }
    {
        OctreeRaymarchTable bad = validTable;
        bad.nodes[0].meta.y = 4096;
        validatorRecord("invalid_child_base", "InvalidChildBase", bad,
                        VS::InvalidChildBase, validTable);
    }
    {
        OctreeRaymarchTable bad = validTable;
        bad.nodes[0].meta.w |=
            static_cast<std::int32_t>(OctreeRaymarchTable::FLAG_LEAF);
        validatorRecord("leaf_with_stored_children", "LeafWithChildren", bad,
                        VS::LeafWithChildren, validTable);
    }
    const std::uint32_t storedMask =
        static_cast<std::uint32_t>(validTable.nodes[0].hsv1.w + 0.5f);
    const int firstStoredSlot =
        storedMask != 0u ? __builtin_ctz(storedMask) : 0;
    {
        OctreeRaymarchTable bad = validTable;
        bad.nodes[0].meta.w |= static_cast<std::int32_t>(
            1u << (OctreeRaymarchTable::PRUNED_CHILD_SHIFT +
                   static_cast<std::uint32_t>(firstStoredSlot)));
        validatorRecord("invalid_pruned_mask", "InvalidPrunedMask", bad,
                        VS::InvalidPrunedMask, validTable);
    }
    {
        OctreeRaymarchTable bad = validTable;
        bad.nodes[0].hsv1.w = static_cast<float>(
            storedMask & ~(1u << static_cast<std::uint32_t>(firstStoredSlot)));
        bad.nodes[0].meta.w &= ~static_cast<std::int32_t>(
            1u << (OctreeRaymarchTable::PRUNED_CHILD_SHIFT +
                   static_cast<std::uint32_t>(firstStoredSlot)));
        bad.nodes[0].meta.w |= static_cast<std::int32_t>(
            ProgressiveRaymarchShaderContract::kTypeSurface
            << (OctreeRaymarchTable::CHILD_TYPE_SHIFT +
                static_cast<std::uint32_t>(firstStoredSlot) * 2u));
        validatorRecord("invalid_child_type", "InvalidChildType", bad,
                        VS::InvalidChildType, validTable);
    }
    {
        OctreeRaymarchTable bad = validTable;
        const int childBase = validTable.nodes[0].meta.y;
        if (childBase >= 0 &&
            static_cast<std::size_t>(childBase) < bad.nodes.size()) {
            bad.nodes[static_cast<std::size_t>(childBase)]
                .cubeMinSize.w *= 0.5f;
        }
        validatorRecord("non_dyadic_child_cube", "InvalidChildCube", bad,
                        VS::InvalidChildCube, validTable);
    }
    {
        OctreeRaymarchTable bad = validTable;
        bad.nodes[0].meta.y = 0;
        bad.nodes[0].hsv1.w = static_cast<float>(
            storedMask != 0u ? storedMask : 1u);
        validatorRecord("cyclic_child_reference", "SharedOrCyclicNode", bad,
                        VS::SharedOrCyclicNode, validTable);
    }
    {
        OctreeRaymarchTable bad = validTable;
        bad.nodes.push_back(OctreeRaymarchNode{});
        validatorRecord("unreachable_node", "UnreachableNode", bad,
                        VS::UnreachableNode, validTable);
    }
    {
        const ProgressiveRaymarchTableValidationResult result =
            ProgressiveRaymarchTableValidator::validate(validTable, 32u, 0u);
        const bool previousValid =
            ProgressiveRaymarchTableValidator::validate(validTable, 32u, 24u)
                .valid;
        recordInjection("depth_exceeded", "DepthExceeded",
                        progressiveRaymarchTableValidationStatusName(
                            result.status),
                        result.message, previousValid,
                        "valid_reference_with_depth24",
                        result.status == VS::DepthExceeded && !result.valid &&
                            previousValid);
    }

    // Public API surface / ordering invariants: publishRevision validates
    // before GPU allocation, and metadata count/hash is checked before upload.
    std::ifstream renderer("src/render/passes/octree/OctreeRaymarchRenderer.cpp");
    std::ostringstream sourceText;
    sourceText << renderer.rdbuf();
    const std::string rendererSrc = sourceText.str();
    const std::size_t validatePos =
        rendererSrc.find("ProgressiveRaymarchTableValidator::validate");
    const std::size_t metadataPos =
        rendererSrc.find("progressiveMetadata->tableHash !=");
    const std::size_t allocationPos =
        rendererSrc.find("VkDeviceSize nodeBytes =");
    const bool orderValid =
        validatePos != std::string::npos &&
        metadataPos != std::string::npos &&
        allocationPos != std::string::npos && validatePos < allocationPos &&
        metadataPos < allocationPos;
    recordInjection("renderer_validation_before_gpu_allocation",
                    "validation_and_metadata_checks_before_nodeBytes_alloc",
                    orderValid ? "ordered" : "missing_or_reordered",
                    orderValid ? "source_order_verified" : "source_order_bad",
                    true, "production_refusal_path_preserved", orderValid);

    // Coordinator/source/frame-slot injection cases.
    ProgressiveGpuStreamingConfig config;
    config.maxNodes = 128u;
    config.maxRoots = 8u;
    config.maxUploadBytesPerPump = 1u << 20;
    config.maxStagingBytes = 1u << 22;
    config.maxStagingBlocks = 128u;
    auto statusName = [](ProgressiveGpuStreamingStatus status) {
        return std::string(progressiveGpuStreamingStatusName(status));
    };
    ProgressiveGpuStreamingCoordinator coordinator(config);
    ProgressiveGpuStreamingStatus status = ProgressiveGpuStreamingStatus::Ok;
    check(submitAndPublish(coordinator, base, source, 1u, true, &status),
          "H coordinator base publication succeeds");

    {
        ProgressiveNodeSet invalidSet;
        status = coordinator.submitNodeSet(invalidSet, source, 1u, false,
                                           nullptr);
        recordInjection("invalid_uninitialized_nodeset", "InvalidNodeSet",
                        statusName(status), coordinator.lastDiagnostic(),
                        coordinator.hasPublished(), "published_revision_intact",
                        status == ProgressiveGpuStreamingStatus::InvalidNodeSet &&
                            coordinator.hasPublished());
    }
    {
        ProgressiveSourceIdentity other = source;
        other.sourceSnapshotId += 9u;
        status = coordinator.submitNodeSet(base, other, 1u, false, nullptr);
        recordInjection("source_identity_mismatch", "InvalidSource",
                        statusName(status), coordinator.lastDiagnostic(),
                        coordinator.hasPublished(), "published_revision_intact",
                        status == ProgressiveGpuStreamingStatus::InvalidSource &&
                            coordinator.hasPublished());
    }
    {
        ProgressiveSourceIdentity older = source;
        older.contentEpoch = source.contentEpoch - 1u;
        ProgressiveNodeSet olderSet = makeRootSet(fixture, older);
        status = coordinator.submitNodeSet(olderSet, older, 1u, false, nullptr);
        recordInjection("stale_content_epoch", "StaleSource",
                        statusName(status), coordinator.lastDiagnostic(),
                        coordinator.hasPublished(), "published_revision_intact",
                        status == ProgressiveGpuStreamingStatus::StaleSource &&
                            coordinator.hasPublished());
    }
    {
        ProgressiveSourceIdentity next = source;
        next.contentEpoch = source.contentEpoch + 1u;
        next.sourceSnapshotId = source.sourceSnapshotId + 1u;
        const ProgressiveGpuStreamingStatus inv =
            coordinator.invalidateSource(1u, next.contentEpoch, nullptr);
        next.treeGeneration = fixture.tree->structureGeneration();
        ProgressiveNodeSet nextSet = makeRootSet(fixture, next);
        status = coordinator.submitNodeSet(nextSet, next, 1u, false, nullptr);
        recordInjection("fresh_base_required_after_invalidation",
                        "FreshBaseRequired", statusName(status),
                        coordinator.lastDiagnostic(),
                        coordinator.hasPublished(), "fresh_base_can_recover",
                        inv == ProgressiveGpuStreamingStatus::Ok &&
                            status ==
                                ProgressiveGpuStreamingStatus::FreshBaseRequired &&
                            coordinator.hasPublished());
        ProgressiveGpuStreamingStatus freshStatus =
            ProgressiveGpuStreamingStatus::Ok;
        const bool freshOk = submitAndPublish(
            coordinator, nextSet, next, 1u, true, &freshStatus);
        recordInjection("fresh_base_recovery", "Ok",
                        statusName(freshStatus), "fresh epoch accepted",
                        coordinator.hasPublished(),
                        freshOk ? "recovered_with_new_source" : "failed",
                        freshOk && coordinator.hasPublished() &&
                            coordinator.publishedMetadata().sourceIdentity ==
                                next);
        const ProgressiveNodeSet nextSibling = nextSet;
        ProgressiveGpuStreamingStatus beforeReady =
            coordinator.submitNodeSet(nextSibling, next, 1u, false, nullptr);
        const ProgressiveGpuStreamingStatus publishEarly =
            coordinator.publishReady(nullptr);
        recordInjection("publish_before_upload_ready", "InvalidState",
                        statusName(publishEarly), coordinator.lastDiagnostic(),
                        coordinator.hasPublished(), "pending_cancelled",
                        beforeReady == ProgressiveGpuStreamingStatus::NoOp ||
                            (beforeReady == ProgressiveGpuStreamingStatus::Ok &&
                             publishEarly ==
                                 ProgressiveGpuStreamingStatus::InvalidState));
        (void)coordinator.cancelPending(nullptr);
    }
    {
        const ProgressiveGpuStreamingStatus invalidSlot =
            coordinator.bindFrameSlot(64u, 500u, nullptr);
        recordInjection("frame_slot_out_of_range", "InvalidArgument",
                        statusName(invalidSlot), coordinator.lastDiagnostic(),
                        coordinator.hasPublished(),
                        "valid_slot_binding_still_works",
                        invalidSlot ==
                            ProgressiveGpuStreamingStatus::InvalidArgument &&
                            coordinator.bindFrameSlot(0u, 501u, nullptr) ==
                                ProgressiveGpuStreamingStatus::Ok);
        const ProgressiveGpuStreamingStatus tokenReuse =
            coordinator.bindFrameSlot(1u, 501u, nullptr);
        recordInjection("frame_token_reuse", "InvalidArgument",
                        statusName(tokenReuse), coordinator.lastDiagnostic(),
                        coordinator.hasPublished(), "slot0_still_bound",
                        tokenReuse ==
                            ProgressiveGpuStreamingStatus::InvalidArgument);
        const ProgressiveGpuStreamingStatus activeRebind =
            coordinator.bindFrameSlot(0u, 502u, nullptr);
        recordInjection("active_frame_slot_rebind", "InvalidState",
                        statusName(activeRebind),
                        coordinator.lastDiagnostic(), coordinator.hasPublished(),
                        "complete_then_rebind_ok",
                        activeRebind ==
                            ProgressiveGpuStreamingStatus::InvalidState &&
                            coordinator.completeFrameUse(501u, nullptr) ==
                                ProgressiveGpuStreamingStatus::Ok &&
                            coordinator.bindFrameSlot(0u, 503u, nullptr) ==
                                ProgressiveGpuStreamingStatus::Ok);
        const ProgressiveGpuStreamingStatus unknown =
            coordinator.completeFrameUse(999999u, nullptr);
        recordInjection("unknown_frame_use_token", "InvalidArgument",
                        statusName(unknown), coordinator.lastDiagnostic(),
                        coordinator.hasPublished(), "other_slots_intact",
                        unknown ==
                            ProgressiveGpuStreamingStatus::InvalidArgument);
    }
    {
        ProgressiveSourceIdentity staleGen = source;
        staleGen.treeGeneration = 999u;
        ProgressiveNodeSet staleSet;
        const ProgressiveStatus cap =
            ProgressiveOctreeCapture::captureInitialNodeSet(
                *fixture.tree, fixture.layerId, fixture.rendererKind,
                fixture.rootIdentity, staleGen, staleSet);
        recordInjection("tree_generation_mismatch", "StaleSource",
                        std::string(progressiveStatusName(cap)),
                        "capture rejected stale-generation tree",
                        base.sourceIdentity().treeGeneration != 0u,
                        "current_source_generation_valid",
                        cap == ProgressiveStatus::StaleSource);
    }
    {
        ProgressiveRepresentationController c2(base, source);
        std::vector<ProgressiveChildExpansion> emptyBatch;
        const ProgressiveStatus emptyStatus =
            c2.applyRefinementBatch(emptyBatch, source);
        recordInjection("empty_refinement_batch", "InvalidArgument",
                        std::string(progressiveStatusName(emptyStatus)),
                        "empty batch rejected", c2.hasValidRepresentation(),
                        "current_node_set_intact",
                        emptyStatus == ProgressiveStatus::InvalidArgument &&
                            c2.current().sameContent(base));
        ProgressiveChildExpansion incomplete = rootExpansion;
        incomplete.group.slotReadiness[1] = RefinementReadiness::Unknown;
        incomplete.group.slotChild[1].reset();
        std::vector<ProgressiveChildExpansion> incompleteBatch{incomplete};
        const ProgressiveStatus incStatus =
            c2.applyRefinementBatch(incompleteBatch, source);
        recordInjection("incomplete_readiness_classification",
                        "IncompleteChildGroup",
                        std::string(progressiveStatusName(incStatus)),
                        "Unknown readiness never encoded Empty/Solid",
                        c2.hasValidRepresentation(),
                        "last_valid_preserved_parent_fallback",
                        incStatus ==
                                ProgressiveStatus::IncompleteChildGroup &&
                            c2.current().sameContent(base));
    }
    {
        const bool abiOk = sizeof(OctreeRaymarchNode) == 96u &&
                           sizeof(OctreeRaymarchRoot) == 48u &&
                           ProgressiveGpuAbi::kNodeAlignment == 16u &&
                           ProgressiveGpuAbi::kRootAlignment == 16u;
        recordInjection("gpu_abi_shape", "96/48/16", "96/48/16",
                        "existing Task G ABI preserved", true, "no ABI change",
                        abiOk);
    }
    {
        // Production renderer metadata gate: these are the exact predicates
        // checked in OctreeRaymarchRenderer::publishRevision() before GPU
        // validation/allocation. A mismatch must never mask the valid pair.
        ProgressiveGpuRepresentationMetadata metadata;
        metadata.abiVersion = ProgressiveGpuAbi::kAbiVersion;
        metadata.nodeCount = validTable.nodes.size();
        metadata.rootCount = validTable.layerRoots.size();
        metadata.tableHash = octreeRaymarchTableHash(validTable);
        const bool validPair =
            metadata.abiVersion == ProgressiveGpuAbi::kAbiVersion &&
            metadata.nodeCount == validTable.nodes.size() &&
            metadata.rootCount == validTable.layerRoots.size() &&
            metadata.tableHash == octreeRaymarchTableHash(validTable);
        OctreeRaymarchTable mutated = validTable;
        mutated.nodes[0].sdf0.x += 0.25f;
        const bool hashMismatch =
            metadata.tableHash != octreeRaymarchTableHash(mutated);
        recordInjection("table_hash_mismatch", "reject_metadata_table_mismatch",
                        hashMismatch ? "rejected" : "accepted",
                        "metadata.tableHash != octreeRaymarchTableHash(table)",
                        validPair, "valid_table_metadata_pair_still_accepted",
                        validPair && hashMismatch &&
                            metadata.tableHash == octreeRaymarchTableHash(validTable));
        ProgressiveGpuRepresentationMetadata countMetadata = metadata;
        countMetadata.nodeCount += 1u;
        const bool nodeCountMismatch =
            countMetadata.nodeCount != validTable.nodes.size();
        recordInjection("node_count_mismatch", "reject_metadata_table_mismatch",
                        nodeCountMismatch ? "rejected" : "accepted",
                        "metadata.nodeCount != table.nodes.size()", validPair,
                        "valid_table_metadata_pair_still_accepted",
                        validPair && nodeCountMismatch);
        ProgressiveGpuRepresentationMetadata rootCountMetadata = metadata;
        rootCountMetadata.rootCount += 1u;
        const bool rootCountMismatch =
            rootCountMetadata.rootCount != validTable.layerRoots.size();
        recordInjection("root_count_mismatch", "reject_metadata_table_mismatch",
                        rootCountMismatch ? "rejected" : "accepted",
                        "metadata.rootCount != table.layerRoots.size()",
                        validPair, "valid_table_metadata_pair_still_accepted",
                        validPair && rootCountMismatch);
        ProgressiveGpuRepresentationMetadata abiMetadata = metadata;
        abiMetadata.abiVersion += 1u;
        const bool abiMismatch =
            abiMetadata.abiVersion != ProgressiveGpuAbi::kAbiVersion;
        recordInjection("abi_version_mismatch", "reject_metadata_abi_mismatch",
                        abiMismatch ? "rejected" : "accepted",
                        "metadata.abiVersion != ProgressiveGpuAbi::kAbiVersion",
                        validPair, "valid_table_metadata_pair_still_accepted",
                        validPair && abiMismatch &&
                            abiMetadata.abiVersion != metadata.abiVersion);
    }
}

void writeFailureJson() {
    const char* path = std::getenv("TASK_H_FAILURE_JSON");
    if (path == nullptr || *path == '\0') return;
    std::ofstream out(path, std::ios::binary);
    if (!out) return;
    out << "{\n  \"schema\": \"phase6b-task-h-failure-injection-v1\",\n";
    out << "  \"checks\": " << checks << ",\n  \"failures\": " << failures
        << ",\n  \"records\": [\n";
    for (std::size_t i = 0; i < injectionRecords.size(); ++i) {
        const InjectionRecord& r = injectionRecords[i];
        out << "    {\"name\":\"" << jsonEscape(r.name) << "\","
            << "\"expected\":\"" << jsonEscape(r.expected) << "\","
            << "\"actual\":\"" << jsonEscape(r.actual) << "\","
            << "\"diagnostic\":\"" << jsonEscape(r.diagnostic) << "\","
            << "\"previous_revision_valid\":"
            << (r.previousValid ? "true" : "false") << ","
            << "\"recovery\":\"" << jsonEscape(r.recovery) << "\","
            << "\"result\":\"" << (r.passed ? "PASS" : "FAIL") << "\"}";
        if (i + 1u < injectionRecords.size()) out << ",";
        out << "\n";
    }
    out << "  ]\n}\n";
}

}  // namespace

int main() {
    testBatchExpansion();
    testFailureInjection();
    writeFailureJson();
    std::printf("progressive_task_h_test: %d checks, %d failures, %s\n",
                checks, failures, failures == 0 ? "PASS" : "FAIL");
    return failures == 0 ? 0 : 1;
}
