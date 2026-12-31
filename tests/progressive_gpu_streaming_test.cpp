// CPU-only Task F acceptance matrix A-H for incremental CPU-to-GPU
// progressive table streaming. Uses actual Task D node sets/controller/table
// builder/parity and the Task F planner, mirror, scheduler and coordinator.
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "src/geometry/octree/raymarch/progressive/ProgressiveTableParity.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuAbi.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuStreamingCoordinator.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuTableMirror.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuUploadPlanBuilder.hpp"
#include "tests/progressive_gpu_streaming_test_support.hpp"

namespace {

using namespace progressive_gpu_streaming_test_support;

int checks = 0;
int failures = 0;

void check(bool condition, const char* what) {
    ++checks;
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

bool completeAllBatches(ProgressiveGpuStreamingCoordinator& coordinator,
                        const ProgressiveGpuStreamingResult& submitted,
                        bool success = true) {
    if (!success) return false;
    bool ok = submitted.batchesSubmitted > 0u;
    for (std::uint64_t id : submitted.submittedBatchIds) {
        ProgressiveGpuStreamingResult done;
        if (coordinator.completeUpload(id, true, 1000u + id, &done) !=
            ProgressiveGpuStreamingStatus::Ok)
            ok = false;
    }
    return ok;
}

bool submitAndPublish(ProgressiveGpuStreamingCoordinator& coordinator,
                      const ProgressiveNodeSet& set,
                      const ProgressiveSourceIdentity& source,
                      std::uint64_t bindingToken, bool freshBase,
                      ProgressiveGpuStreamingResult* outPub = nullptr) {
    if (coordinator.submitNodeSet(set, source, bindingToken, freshBase,
                                  nullptr) !=
        ProgressiveGpuStreamingStatus::Ok)
        return false;
    for (int guard = 0; guard < 64; ++guard) {
        if (!coordinator.hasPending()) break;
        if (!coordinator.pendingReadyToPublish()) {
            ProgressiveGpuStreamingResult pumped;
            const ProgressiveGpuStreamingStatus pumpStatus =
                coordinator.pump(&pumped);
            if (pumpStatus == ProgressiveGpuStreamingStatus::Ok) {
                if (!completeAllBatches(coordinator, pumped)) return false;
                continue;
            }
            return false;
        }
        ProgressiveGpuStreamingResult published;
        if (coordinator.publishReady(&published) !=
            ProgressiveGpuStreamingStatus::Ok)
            return false;
        if (outPub) *outPub = published;
        return true;
    }
    return false;
}

void testVersionAndSource() {
    auto fixtures = makeFixtureTrees();
    const ProgressiveSourceIdentity source = sourceFor(10u, 1u, 3u, 4u);
    ProgressiveNodeSet roots;
    check(captureRoots(fixtures, source, roots), "A roots captured");
    const ProgressiveGpuStreamingConfig config = smallConfig();

    ProgressiveGpuStreamingCoordinator coordinator(config);
    const auto wrongSource = sourceFor(11u, 1u, 3u, 4u);
    check(coordinator.submitNodeSet(roots, wrongSource, 1u, false) ==
              ProgressiveGpuStreamingStatus::InvalidSource,
          "A source identity mismatch rejected");
    check(coordinator.submitNodeSet(roots, source, 0u, false) ==
              ProgressiveGpuStreamingStatus::InvalidArgument,
          "A zero binding token rejected");
    ProgressiveGpuStreamingConfig invalid = config;
    invalid.maxStagingBytes = 0u;
    ProgressiveGpuStreamingCoordinator invalidCoordinator(invalid);
    check(invalidCoordinator.submitNodeSet(roots, source, 1u, false) ==
              ProgressiveGpuStreamingStatus::InvalidArgument,
          "A invalid streaming config rejected");

    ProgressiveGpuStreamingResult submit;
    check(coordinator.submitNodeSet(roots, source, 1u, false, &submit) ==
              ProgressiveGpuStreamingStatus::Ok,
          "A valid initial submission accepted");
    check(coordinator.hasPending() && !coordinator.hasPublished() &&
              !coordinator.pendingReadyToPublish(),
          "A initial representation unpublished before upload completion");
    const auto* plan = coordinator.pendingPlan();
    check(plan && plan->fullReplacement &&
              plan->fallbackReason ==
                  ProgressiveGpuPlanFallbackReason::InitialUpload &&
              plan->operations.size() == 2u &&
              plan->changedBytes == plan->nodeBytes + plan->rootBytes,
          "A initial plan is full node+root upload");
    const auto* pendingMeta = coordinator.pendingMetadata();
    check(pendingMeta &&
              pendingMeta->sourceIdentity == source &&
              pendingMeta->version == roots.version() &&
              pendingMeta->abiVersion == ProgressiveGpuAbi::kAbiVersion &&
              pendingMeta->nodeCount == roots.nodeCount(),
          "A pending metadata carries exact version/source/ABI");
    check(submit.operationsPlanned == 2u && submit.planAvoidedBytes == 0u &&
              coordinator.stagingBytesUsed() == plan->changedBytes &&
              coordinator.stagingBlockCount() == 2u,
          "A owned staging accounting recorded");

    ProgressiveGpuStreamingStatus publishBeforeReady =
        coordinator.publishReady(nullptr);
    check(publishBeforeReady == ProgressiveGpuStreamingStatus::InvalidState,
          "A unpublished plan cannot publish before completion");
    ProgressiveGpuStreamingResult pumped;
    check(coordinator.pump(&pumped) == ProgressiveGpuStreamingStatus::Ok &&
              pumped.batchesSubmitted == 1u &&
              pumped.submittedBatchIds.size() == 1u,
          "A pump submits upload batch");
    check(coordinator.completeUpload(9999u, true, 1u) ==
              ProgressiveGpuStreamingStatus::UnknownBatch,
          "A unknown batch id rejected");
    check(completeAllBatches(coordinator, pumped), "A batch completion ok");
    check(coordinator.pendingReadyToPublish() &&
              coordinator.outstandingBatchCount() == 0u,
          "A all uploads complete makes representation publish-ready");
    ProgressiveGpuStreamingResult published;
    check(coordinator.publishReady(&published) ==
              ProgressiveGpuStreamingStatus::Ok,
          "A publishReady publishes complete representation");
    check(coordinator.hasPublished() && !coordinator.hasPending() &&
              published.publications == 1u &&
              published.publicationSequence == 1u &&
              coordinator.publishedMetadata().publicationSequence == 1u &&
              coordinator.publishedMetadata().version == roots.version() &&
              coordinator.publishedMetadata().sourceIdentity == source &&
              coordinator.publishedMetadata().state ==
                  ProgressiveGpuRepresentationState::Published,
          "A published metadata exact version/source/sequence");
    check(coordinator.stagingBytesUsed() == 0u &&
              coordinator.stagingBlockCount() == 0u,
          "A staging released after publish");

    // No-op identical table: metadata adopted without a transfer/retire.
    check(coordinator.bindFrameSlot(0u, 50u) ==
              ProgressiveGpuStreamingStatus::Ok,
          "A frame slot binds published representation");
    ProgressiveGpuStreamingResult noop;
    check(coordinator.submitNodeSet(roots, source, 1u, false, &noop) ==
              ProgressiveGpuStreamingStatus::NoOp,
          "A identical table is a no-op");
    check(noop.noOpPublications == 1u && noop.publications == 1u &&
              coordinator.retiredRepresentationCount() == 0u &&
              coordinator.hasPublished() &&
              coordinator.activeFrameUseCount() == 1u,
          "A no-op adopts metadata without resource transfer/retirement");
    check(coordinator.completeFrameUse(50u) ==
              ProgressiveGpuStreamingStatus::Ok,
          "A no-op keeps use token valid");
    check(coordinator.releaseFrameSlot(0u) ==
              ProgressiveGpuStreamingStatus::Ok,
          "A frame slot released");

    // Task D/E source invalidation requires a fresh base.
    ProgressiveGpuStreamingResult invalidated;
    check(coordinator.invalidateSource(1u, 20u, &invalidated) ==
              ProgressiveGpuStreamingStatus::Ok &&
              invalidated.sourceInvalidations == 1u &&
              coordinator.freshBaseRequired(),
          "A source invalidation requires fresh base");
    check(coordinator.submitNodeSet(roots, source, 1u, false) ==
              ProgressiveGpuStreamingStatus::FreshBaseRequired,
          "A stale source cannot upload without fresh base");
    const ProgressiveSourceIdentity staleEpoch = sourceFor(19u, 1u, 3u, 4u);
    ProgressiveNodeSet staleRoots;
    check(captureRoots(fixtures, staleEpoch, staleRoots), "A stale roots");
    check(coordinator.submitNodeSet(staleRoots, staleEpoch, 1u, true) ==
              ProgressiveGpuStreamingStatus::StaleSource,
          "A stale content epoch rejected");
    const ProgressiveSourceIdentity freshSource = sourceFor(20u, 1u, 5u, 6u);
    ProgressiveNodeSet freshRoots;
    check(captureRoots(fixtures, freshSource, freshRoots), "A fresh roots");
    ProgressiveGpuStreamingResult freshSubmit;
    check(coordinator.submitNodeSet(freshRoots, freshSource, 1u, true,
                                    &freshSubmit) ==
              ProgressiveGpuStreamingStatus::Ok &&
              coordinator.pendingPlan() &&
              coordinator.pendingPlan()->fullReplacement &&
              coordinator.pendingPlan()->fallbackReason ==
                  ProgressiveGpuPlanFallbackReason::FreshBase,
          "A fresh base uses full replacement plan");
    check(!coordinator.publishedTable() ||
              coordinator.publishedMetadata().sourceIdentity == source,
          "A fresh pending upload preserves prior published source/frames");
    ProgressiveGpuStreamingResult cancelled;
    check(coordinator.cancelPending(&cancelled) ==
              ProgressiveGpuStreamingStatus::Ok &&
              cancelled.cancelledPending == 1u && !coordinator.hasPending(),
          "A pending upload cancellation releases staging");
    // Binding change invalidates pending and requires another fresh base.
    const ProgressiveSourceIdentity source2 = sourceFor(21u, 1u, 6u, 7u);
    ProgressiveNodeSet roots2;
    check(captureRoots(fixtures, source2, roots2), "A binding roots");
    check(coordinator.submitNodeSet(roots2, source2, 1u, true) ==
              ProgressiveGpuStreamingStatus::Ok,
          "A pre-binding fresh submit accepted");
    ProgressiveGpuStreamingResult rebound;
    const ProgressiveSourceIdentity source3 = sourceFor(22u, 1u, 7u, 8u);
    ProgressiveNodeSet roots3;
    check(captureRoots(fixtures, source3, roots3), "A rebound roots");
    check(coordinator.submitNodeSet(roots3, source3, 2u, false, &rebound) ==
              ProgressiveGpuStreamingStatus::FreshBaseRequired,
          "A binding change cancels pending and requires fresh base");
    check(rebound.supersededPending == 1u && !coordinator.hasPending(),
          "A binding change records pending supersession");
    check(coordinator.publishedMetadata().sourceIdentity == source &&
              coordinator.publishedTable() != nullptr,
          "A source/binding invalidation preserves published representation");
}

void testUploadPlanning() {
    auto fixtures = makeFixtureTrees();
    const ProgressiveSourceIdentity source = sourceFor(30u, 1u, 1u, 1u);
    ProgressiveNodeSet roots;
    check(captureRoots(fixtures, source, roots), "B roots captured");
    ProgressiveNodeSet baseSet = roots;
    check(expandOneParent(fixtures, source, fixtures[0]->rootIdentity, baseSet),
          "B base root expanded for multi-record planning");
    ProgressiveGpuStreamingConfig config = smallConfig();
    OctreeRaymarchTable base;
    check(buildTable(baseSet, config, base), "B base table built");
    ProgressiveGpuRepresentationMetadata baseMeta;
    baseMeta.version = baseSet.version();
    baseMeta.sourceIdentity = source;
    baseMeta.abiVersion = ProgressiveGpuAbi::kAbiVersion;
    baseMeta.nodeCount = static_cast<std::uint32_t>(base.nodes.size());
    baseMeta.rootCount = static_cast<std::uint32_t>(base.layerRoots.size());
    baseMeta.state = ProgressiveGpuRepresentationState::Published;

    ProgressiveGpuUploadPlan full;
    check(ProgressiveGpuUploadPlanBuilder::build(
              nullptr, nullptr, base, roots.version(), source, config, false,
              full) == ProgressiveGpuStreamingStatus::Ok &&
              full.fullReplacement && full.operations.size() == 2u &&
              full.operations[0].kind ==
                  ProgressiveGpuUploadOperationKind::NodeFull &&
              full.operations[1].kind ==
                  ProgressiveGpuUploadOperationKind::RootFull &&
              full.fallbackReason ==
                  ProgressiveGpuPlanFallbackReason::InitialUpload,
          "B initial plan full node+root operations");

    ProgressiveGpuUploadPlan noop;
    check(ProgressiveGpuUploadPlanBuilder::build(
              &base, &baseMeta, base, roots.version(), source, config, false,
              noop) == ProgressiveGpuStreamingStatus::NoOp &&
              noop.noOp && noop.operations.empty() &&
              noop.avoidedBytes == noop.nodeBytes + noop.rootBytes,
          "B identical table produces deterministic no-op plan");
    ProgressiveGpuUploadPlan fresh;
    check(ProgressiveGpuUploadPlanBuilder::build(
              &base, &baseMeta, base, roots.version(), source, config, true,
              fresh) == ProgressiveGpuStreamingStatus::Ok &&
              fresh.fullReplacement &&
              fresh.fallbackReason == ProgressiveGpuPlanFallbackReason::FreshBase,
          "B fresh base forces full replacement even for equal bytes");

    OctreeRaymarchTable nodeChanged = base;
    mutateNodeSdf(nodeChanged, 0u, 42.0f);
    ProgressiveGpuUploadPlan nodePlan;
    check(ProgressiveGpuUploadPlanBuilder::build(
              &base, &baseMeta, nodeChanged, roots.version(), source, config,
              false, nodePlan) == ProgressiveGpuStreamingStatus::Ok &&
              !nodePlan.fullReplacement && !nodePlan.noOp &&
              nodePlan.nodeRangeCount == 1u && nodePlan.rootRangeCount == 0u &&
              nodePlan.changedBytes == sizeof(OctreeRaymarchNode) &&
              nodePlan.avoidedBytes > 0u &&
              nodePlan.operations.size() == 1u &&
              nodePlan.operations[0].kind ==
                  ProgressiveGpuUploadOperationKind::NodeRange &&
              nodePlan.operations[0].offset == 0u &&
              nodePlan.operations[0].size == sizeof(OctreeRaymarchNode) &&
              nodePlan.operations[0].data &&
              std::memcmp(nodePlan.operations[0].data->data(),
                          &nodeChanged.nodes[0],
                          sizeof(OctreeRaymarchNode)) == 0,
          "B changed node produces owned incremental range operation");
    ProgressiveGpuUploadPlan nodePlan2;
    check(ProgressiveGpuUploadPlanBuilder::build(
              &base, &baseMeta, nodeChanged, roots.version(), source, config,
              false, nodePlan2) == ProgressiveGpuStreamingStatus::Ok &&
              nodePlan2.operations.size() == nodePlan.operations.size() &&
              nodePlan2.changedBytes == nodePlan.changedBytes &&
              nodePlan2.operations[0].offset ==
                  nodePlan.operations[0].offset &&
              nodePlan2.operations[0].data &&
              nodePlan.operations[0].data &&
              *nodePlan2.operations[0].data == *nodePlan.operations[0].data,
          "B upload plan deterministic for identical input");

    OctreeRaymarchTable rootChanged = base;
    rootChanged.layerRoots[0].surfaceMin.x += 3.0f;
    ProgressiveGpuUploadPlan rootPlan;
    check(ProgressiveGpuUploadPlanBuilder::build(
              &base, &baseMeta, rootChanged, roots.version(), source, config,
              false, rootPlan) == ProgressiveGpuStreamingStatus::Ok &&
              !rootPlan.fullReplacement && rootPlan.rootRangeCount == 1u &&
              rootPlan.nodeRangeCount == 0u &&
              rootPlan.changedBytes == sizeof(OctreeRaymarchRoot) &&
              rootPlan.operations.size() == 1u &&
              rootPlan.operations[0].kind ==
                  ProgressiveGpuUploadOperationKind::RootRange,
          "B changed root produces incremental root range");

    // Sparse ranges and coalescing.
    ProgressiveGpuStreamingConfig sparseConfig = config;
    sparseConfig.fullReplacementByteFraction = 1.0;
    sparseConfig.coalesceGapBytes = 0u;
    sparseConfig.maxIncrementalRanges = 64u;
    OctreeRaymarchTable sparseTarget = base;
    mutateNodeSdf(sparseTarget, 0u, 1.5f);
    mutateNodeSdf(sparseTarget, base.nodes.size() - 1u, 2.5f);
    ProgressiveGpuUploadPlan sparse;
    check(ProgressiveGpuUploadPlanBuilder::build(
              &base, &baseMeta, sparseTarget, roots.version(), source,
              sparseConfig, false, sparse) ==
              ProgressiveGpuStreamingStatus::Ok &&
              !sparse.fullReplacement && sparse.nodeRangeCount == 2u &&
              sparse.changedBytes == 2u * sizeof(OctreeRaymarchNode),
          "B sparse node changes produce separate ranges");
    ProgressiveGpuStreamingConfig coalesceConfig = sparseConfig;
    coalesceConfig.coalesceGapBytes =
        1024u;  // aligned gap larger than both records
    ProgressiveGpuUploadPlan coalesced;
    check(ProgressiveGpuUploadPlanBuilder::build(
              &base, &baseMeta, sparseTarget, roots.version(), source,
              coalesceConfig, false, coalesced) ==
              ProgressiveGpuStreamingStatus::Ok &&
              coalesced.nodeRangeCount == 1u &&
              coalesced.changedBytes > sparse.changedBytes,
          "B coalescing merges sparse ranges and accounts for gap bytes");
    ProgressiveGpuStreamingConfig oneRange = sparseConfig;
    oneRange.maxIncrementalRanges = 1u;
    ProgressiveGpuUploadPlan fullTooMany;
    check(ProgressiveGpuUploadPlanBuilder::build(
              &base, &baseMeta, sparseTarget, roots.version(), source,
              oneRange, false, fullTooMany) ==
              ProgressiveGpuStreamingStatus::Ok &&
              fullTooMany.fullReplacement &&
              fullTooMany.fallbackReason ==
                  ProgressiveGpuPlanFallbackReason::TooManyIncrementalRanges,
          "B too many incremental ranges fall back to full replacement");
    ProgressiveGpuStreamingConfig lowFraction = config;
    lowFraction.fullReplacementByteFraction = 0.05;
    ProgressiveGpuUploadPlan fullFraction;
    check(ProgressiveGpuUploadPlanBuilder::build(
              &base, &baseMeta, nodeChanged, roots.version(), source,
              lowFraction, false, fullFraction) ==
              ProgressiveGpuStreamingStatus::Ok &&
              fullFraction.fullReplacement &&
              fullFraction.fallbackReason ==
                  ProgressiveGpuPlanFallbackReason::ChangedByteFractionThreshold,
          "B byte fraction threshold falls back to full replacement");

    // Capacity growth / logical truncation plans.
    OctreeRaymarchTable grown = base;
    grown.nodes.push_back(OctreeRaymarchNode{});
    grown.nodes.back().sdf0.x = 7.0f;
    ProgressiveGpuStreamingConfig growthConfig = sparseConfig;
    growthConfig.coalesceGapBytes = 0u;
    ProgressiveGpuUploadPlan grownPlan;
    check(ProgressiveGpuUploadPlanBuilder::build(
              &base, &baseMeta, grown, roots.version(), source, growthConfig,
              false, grownPlan) == ProgressiveGpuStreamingStatus::Ok &&
              !grownPlan.fullReplacement && grownPlan.changedBytes ==
                  sizeof(OctreeRaymarchNode) &&
              grownPlan.operations.size() == 1u &&
              grownPlan.operations[0].offset ==
                  base.nodes.size() * sizeof(OctreeRaymarchNode),
          "B capacity growth incremental tail range");
    OctreeRaymarchTable truncated = base;
    truncated.nodes.pop_back();
    if (!truncated.layerRoots.empty() &&
        truncated.layerRoots.back().nodeIndex >= truncated.nodes.size()) {
        truncated.layerRoots.pop_back();
        if (!truncated.layerProceduralBrushes.empty())
            truncated.layerProceduralBrushes.pop_back();
        if (!truncated.layerBrushIndices.empty())
            truncated.layerBrushIndices.pop_back();
        truncated.rebuildActiveProceduralBrushes();
    }
    ProgressiveGpuUploadPlan shrinkPlan;
    check(ProgressiveGpuUploadPlanBuilder::build(
              &base, &baseMeta, truncated, roots.version(), source,
              growthConfig, false, shrinkPlan) ==
              ProgressiveGpuStreamingStatus::Ok &&
              shrinkPlan.fullReplacement &&
              shrinkPlan.fallbackReason ==
                  ProgressiveGpuPlanFallbackReason::NodeCountChanged,
          "B logical truncation uses safe full replacement fallback");
    if (base.nodes.size() >= 2u) {
        mutateNodeSdf(truncated, 0u, 9.0f);
        ProgressiveGpuUploadPlan truncChanged;
        check(ProgressiveGpuUploadPlanBuilder::build(
                  &base, &baseMeta, truncated, roots.version(), source,
                  growthConfig, false, truncChanged) ==
                  ProgressiveGpuStreamingStatus::Ok &&
                  truncChanged.fullReplacement &&
                  truncChanged.changedBytes ==
                      truncChanged.nodeBytes + truncChanged.rootBytes,
              "B truncation plan with edits remains complete full replacement");
    }

    // Rejections: invalid targets, overflow, tampered plan operations.
    OctreeRaymarchTable invalidTarget = base;
    invalidTarget.layerRoots[0].nodeIndex = 99999u;
    ProgressiveGpuUploadPlan rejected;
    check(ProgressiveGpuUploadPlanBuilder::build(
              &base, &baseMeta, invalidTarget, roots.version(), source,
              config, false, rejected) ==
              ProgressiveGpuStreamingStatus::InvalidPlan,
          "B invalid root node index rejected");
    OctreeRaymarchTable emptyTarget;
    emptyTarget.layerRoots.push_back(OctreeRaymarchRoot{});
    check(ProgressiveGpuUploadPlanBuilder::build(
              &base, &baseMeta, emptyTarget, roots.version(), source, config,
              false, rejected) == ProgressiveGpuStreamingStatus::InvalidPlan,
          "B empty target table rejected");
    check(ProgressiveGpuUploadPlanBuilder::build(
              &base, &baseMeta, base, ProgressiveVersion{}, source, config,
              false, rejected) == ProgressiveGpuStreamingStatus::InvalidArgument,
          "B zero target version rejected");
    ProgressiveGpuUploadPlan badPlan = nodePlan;
    badPlan.operations[0].offset = 3u;
    check(!ProgressiveGpuUploadPlanBuilder::validatePlan(badPlan),
          "B unaligned operation rejected by plan validator");
    badPlan = nodePlan;
    badPlan.operations[0].size = sizeof(OctreeRaymarchNode) * 100000u;
    check(!ProgressiveGpuUploadPlanBuilder::validatePlan(badPlan),
          "B out-of-bounds operation rejected by plan validator");
    badPlan = nodePlan;
    ProgressiveGpuUploadOperation duplicate = badPlan.operations[0];
    duplicate.index = 1u;
    badPlan.operations.push_back(duplicate);
    badPlan.nodeRangeCount = 2u;
    badPlan.changedBytes += duplicate.size;
    check(!ProgressiveGpuUploadPlanBuilder::validatePlan(badPlan),
          "B overlapping operations rejected by plan validator");
}

void testMirrorAndParity() {
    auto fixtures = makeFixtureTrees();
    const ProgressiveSourceIdentity source = sourceFor(40u, 1u, 1u, 1u);
    ProgressiveNodeSet rootSet;
    check(captureRoots(fixtures, source, rootSet), "C roots captured");
    ProgressiveGpuStreamingConfig config = smallConfig();

    // Multi-successive actual refinements, with exact CPU mirror parity.
    ProgressiveNodeSet rootExpanded;
    // Expand root of each layer sequentially using real controller.
    {
        ProgressiveNodeSet current = rootSet;
        for (const auto& fixture : fixtures) {
            ProgressiveRepresentationController c(current, source);
            const std::array<WorkIdentity, 8> childIds =
                childIdentitiesFor(fixture->rootIdentity);
            ProgressiveChildGroup group;
            std::vector<ProgressiveNode> childNodes;
            check(ProgressiveOctreeCapture::captureDirectChildrenAtPath(
                      *fixture->tree, {}, fixture->rootIdentity, childIds,
                      source, group, childNodes) == ProgressiveStatus::Ok,
                  "C root direct children captured");
            check(c.stageRefinement(fixture->rootIdentity, group, childNodes,
                                    source) == ProgressiveStatus::Ok &&
                      c.evaluateEligibility(source) == ProgressiveStatus::Ok &&
                      c.commit(source) == ProgressiveStatus::Ok,
                  "C root expansion committed via Task D controller");
            current = c.current();
        }
        rootExpanded = current;
    }
    ProgressiveNodeSet deepSet = rootExpanded;
    check(expandOneParent(fixtures, source,
                          childIdentitiesFor(fixtures.back()->rootIdentity)
                              [4],
                          deepSet),
          "C last-layer child expansion committed");
    ProgressiveNodeSet deepSet2 = deepSet;
    check(expandOneParent(fixtures, source,
                          childIdentitiesFor(fixtures[0]->rootIdentity)[4],
                          deepSet2),
          "C second layer child expansion committed");

    OctreeRaymarchTable rootTable;
    OctreeRaymarchTable deepTable;
    OctreeRaymarchTable deepTable2;
    check(buildTable(rootExpanded, config, rootTable) &&
              buildTable(deepSet, config, deepTable) &&
              buildTable(deepSet2, config, deepTable2),
          "C actual progressive tables built");

    ProgressiveGpuTableMirror mirror;
    ProgressiveGpuUploadPlan fullPlan;
    check(ProgressiveGpuUploadPlanBuilder::build(
              nullptr, nullptr, rootTable, rootExpanded.version(), source,
              config, false, fullPlan) == ProgressiveGpuStreamingStatus::Ok &&
              mirror.initialize(nullptr, fullPlan, rootTable) &&
              mirror.applyOperations(fullPlan.operations) &&
              mirror.exactMatches(rootTable) && mirror.semanticMatches(rootTable),
          "C full mirror reconstruction exact and parity-valid");

    ProgressiveGpuUploadPlan incrementalPlan;
    check(ProgressiveGpuUploadPlanBuilder::build(
              &rootTable, nullptr, deepTable, deepSet.version(), source,
              config, false, incrementalPlan) ==
              ProgressiveGpuStreamingStatus::Ok &&
              !incrementalPlan.fullReplacement &&
              incrementalPlan.avoidedBytes > 0u &&
              mirror.initialize(&rootTable, incrementalPlan, deepTable) &&
              mirror.applyOperations(incrementalPlan.operations) &&
              mirror.exactMatches(deepTable) && mirror.semanticMatches(deepTable),
          "C actual refinement incremental mirror reconstructs exact table");
    OctreeRaymarchTable freshDeep;
    check(buildTable(deepSet, config, freshDeep) &&
              tableBytesEqual(mirror.table(), freshDeep) &&
              ProgressiveTableParity::compare(mirror.table(), freshDeep).equal,
          "C incremental mirror equals deterministic fresh full build");
    check(mirror.table().layerProceduralBrushes ==
              freshDeep.layerProceduralBrushes &&
              mirror.table().layerBrushIndices ==
                  freshDeep.layerBrushIndices &&
              mirror.table().activeProceduralBrushes ==
                  freshDeep.activeProceduralBrushes &&
              mirror.table().activeBrushIndices == freshDeep.activeBrushIndices,
          "C mirror preserves host brush provenance metadata");

    ProgressiveGpuUploadPlan secondPlan;
    check(ProgressiveGpuUploadPlanBuilder::build(
              &deepTable, nullptr, deepTable2, deepSet2.version(), source,
              config, false, secondPlan) == ProgressiveGpuStreamingStatus::Ok,
          "C second successive plan built");
    ProgressiveGpuTableMirror secondMirror;
    check(secondMirror.initialize(&deepTable, secondPlan, deepTable2) &&
              secondMirror.applyOperations(secondPlan.operations) &&
              secondMirror.exactMatches(deepTable2) &&
              secondMirror.semanticMatches(deepTable2),
          "C multiple successive refinements reconstruct exact table");

    // Failed operation leaves mirror unchanged (transactional application).
    const OctreeRaymarchTable before = mirror.table();
    ProgressiveGpuUploadOperation bad = incrementalPlan.operations.front();
    auto wrong = std::make_shared<std::vector<std::uint8_t>>(*bad.data);
    wrong->pop_back();
    bad.data = wrong;
    check(!mirror.applyOperations({bad}) &&
              tableBytesEqual(mirror.table(), before),
          "C failed operation leaves CPU mirror bytes unchanged");
    auto badOffset = incrementalPlan.operations.front();
    badOffset.offset = mirror.nodeCount() * sizeof(OctreeRaymarchNode);
    check(!mirror.applyOperations({badOffset}) &&
              tableBytesEqual(mirror.table(), before),
          "C out-of-range operation leaves CPU mirror unchanged");

    // Coordinator failure path preserves published table/mirror.
    ProgressiveGpuStreamingCoordinator coordinator(config);
    check(submitAndPublish(coordinator, rootExpanded, source, 1u, false,
                           nullptr),
          "C coordinator publishes root-expanded table");
    const OctreeRaymarchTable publishedBefore = *coordinator.publishedTable();
    check(coordinator.submitNodeSet(deepSet, source, 1u, false) ==
              ProgressiveGpuStreamingStatus::Ok,
          "C refinement pending submitted");
    ProgressiveGpuStreamingResult failedPump;
    check(coordinator.pump(&failedPump) == ProgressiveGpuStreamingStatus::Ok,
          "C refinement batch submitted");
    if (!failedPump.submittedBatchIds.empty()) {
        check(coordinator.completeUpload(failedPump.submittedBatchIds.front(),
                                         false, 9u) ==
                  ProgressiveGpuStreamingStatus::UploadFailed,
              "C failed upload reports UploadFailed");
    }
    check(coordinator.hasPublished() && !coordinator.hasPending() &&
              tableBytesEqual(*coordinator.publishedTable(), publishedBefore) &&
              coordinator.publishedMetadata().version ==
                  rootExpanded.version(),
          "C failed upload preserves published representation and mirror");
}

void testSchedulerBudgets() {
    auto fixtures = makeFixtureTrees();
    const ProgressiveSourceIdentity source = sourceFor(50u, 1u, 1u, 1u);
    ProgressiveNodeSet roots;
    check(captureRoots(fixtures, source, roots), "D roots captured");
    const OctreeRaymarchTable dummy = [&]() {
        OctreeRaymarchTable t;
        (void)buildTable(roots, smallConfig(), t);
        return t;
    }();
    const std::size_t nodeBytes = dummy.nodes.size() *
                                  sizeof(OctreeRaymarchNode);
    const std::size_t rootBytes = dummy.layerRoots.size() *
                                  sizeof(OctreeRaymarchRoot);

    // Per-pump op budget splits full plan into one batch per pump.
    ProgressiveGpuStreamingConfig config = smallConfig();
    config.maxUploadOpsPerPump = 1u;
    config.maxUploadBytesPerPump = std::max(nodeBytes, rootBytes);
    config.maxOutstandingBatches = 1u;
    ProgressiveGpuStreamingCoordinator coordinator(config);
    check(coordinator.submitNodeSet(roots, source, 1u, false) ==
              ProgressiveGpuStreamingStatus::Ok,
          "D budget coordinator submission accepted");
    ProgressiveGpuStreamingResult first;
    check(coordinator.pump(&first) == ProgressiveGpuStreamingStatus::Ok &&
              first.batchesSubmitted == 1u && first.operationsSubmitted == 1u,
          "D per-pump op budget submits one operation");
    ProgressiveGpuStreamingResult blocked;
    check(coordinator.pump(&blocked) ==
              ProgressiveGpuStreamingStatus::BudgetBlocked &&
              blocked.deferredByOutstandingCap >= 1u &&
              coordinator.outstandingBatchCount() == 1u,
          "D outstanding batch cap defers further submission");
    check(completeAllBatches(coordinator, first), "D first batch completed");
    ProgressiveGpuStreamingResult secondPump;
    check(coordinator.pump(&secondPump) == ProgressiveGpuStreamingStatus::Ok &&
              secondPump.operationsSubmitted >= 1u &&
              secondPump.submittedBatchIds.size() == 1u,
          "D deferred upload resumes on next pump");
    check(completeAllBatches(coordinator, secondPump) &&
              coordinator.pendingReadyToPublish() &&
              coordinator.publishReady() == ProgressiveGpuStreamingStatus::Ok,
          "D resumed upload completes and publishes");

    // Per-pump byte budget stops before an operation that does not fit.
    ProgressiveGpuStreamingConfig byteConfig = smallConfig();
    byteConfig.maxUploadOpsPerPump = 8u;
    byteConfig.maxUploadBytesPerPump = nodeBytes;
    byteConfig.maxOutstandingBatches = 4u;
    ProgressiveGpuStreamingCoordinator byteCoordinator(byteConfig);
    check(byteCoordinator.submitNodeSet(roots, source, 1u, false) ==
              ProgressiveGpuStreamingStatus::Ok,
          "D byte-budget submission accepted");
    ProgressiveGpuStreamingResult byteFirst;
    check(byteCoordinator.pump(&byteFirst) ==
              ProgressiveGpuStreamingStatus::Ok &&
              byteFirst.uploadBytesSubmitted == nodeBytes,
          "D per-pump byte budget limits batch");
    ProgressiveGpuStreamingResult byteSecond;
    check(byteCoordinator.pump(&byteSecond) ==
              ProgressiveGpuStreamingStatus::Ok &&
              byteSecond.uploadBytesSubmitted == rootBytes &&
              byteSecond.operationsSubmitted == 1u,
          "D remaining operation submitted in next pump");
    check(completeAllBatches(byteCoordinator, byteFirst) &&
              completeAllBatches(byteCoordinator, byteSecond) &&
              byteCoordinator.pendingReadyToPublish(),
          "D byte budget resumption completes");

    // Single operation larger than per-pump byte budget rejected.
    ProgressiveGpuStreamingConfig tinyBytes = smallConfig();
    tinyBytes.maxUploadBytesPerPump = std::max<std::size_t>(16u, nodeBytes / 2u);
    ProgressiveGpuStreamingCoordinator tinyCoordinator(tinyBytes);
    check(tinyCoordinator.submitNodeSet(roots, source, 1u, false) ==
              ProgressiveGpuStreamingStatus::UploadTooLarge,
          "D operation larger than per-pump byte budget rejected");

    // Staging caps.
    ProgressiveGpuStreamingConfig stagingCap = smallConfig();
    stagingCap.maxStagingBytes = nodeBytes;  // less than node+root
    ProgressiveGpuStreamingCoordinator stagingCoordinator(stagingCap);
    check(stagingCoordinator.submitNodeSet(roots, source, 1u, false) ==
              ProgressiveGpuStreamingStatus::StagingCapExceeded,
          "D staging byte cap rejects oversized plan");
    ProgressiveGpuStreamingConfig blockCap = smallConfig();
    blockCap.maxStagingBlocks = 1u;
    ProgressiveGpuStreamingCoordinator blockCoordinator(blockCap);
    check(blockCoordinator.submitNodeSet(roots, source, 1u, false) ==
              ProgressiveGpuStreamingStatus::StagingCapExceeded,
          "D staging block cap rejects oversized plan");

    // Supersession and cancellation free bounded staging.
    ProgressiveGpuStreamingConfig simple = smallConfig();
    ProgressiveGpuStreamingCoordinator supersede(simple);
    check(supersede.submitNodeSet(roots, source, 1u, false) ==
              ProgressiveGpuStreamingStatus::Ok &&
              supersede.stagingBytesUsed() > 0u,
          "D pending staging allocated");
    ProgressiveGpuStreamingResult secondSubmit;
    check(supersede.submitNodeSet(roots, source, 1u, false, &secondSubmit) ==
              ProgressiveGpuStreamingStatus::Ok &&
              secondSubmit.supersededPending == 1u &&
              supersede.stagingBlockCount() == 2u,
          "D new submission cancels/supersedes bounded unpublished plan");
    ProgressiveGpuStreamingResult cancelled;
    check(supersede.cancelPending(&cancelled) ==
              ProgressiveGpuStreamingStatus::Ok &&
              cancelled.cancelledPending == 1u &&
              supersede.stagingBytesUsed() == 0u &&
              supersede.stagingBlockCount() == 0u,
          "D cancellation releases all staging");

    // Deterministic replay.
    ProgressiveGpuStreamingCoordinator replayA(simple);
    ProgressiveGpuStreamingCoordinator replayB(simple);
    (void)replayA.submitNodeSet(roots, source, 1u, false);
    (void)replayB.submitNodeSet(roots, source, 1u, false);
    ProgressiveGpuStreamingResult aPump;
    ProgressiveGpuStreamingResult bPump;
    check(replayA.pump(&aPump) == replayB.pump(&bPump) &&
              aPump.submittedBatchIds == bPump.submittedBatchIds &&
              aPump.operationsSubmitted == bPump.operationsSubmitted &&
              aPump.uploadBytesSubmitted == bPump.uploadBytesSubmitted &&
              replayA.pendingPlan() && replayB.pendingPlan() &&
              replayA.pendingPlan()->operations.size() ==
                  replayB.pendingPlan()->operations.size() &&
              replayA.pendingPlan()->changedBytes ==
                  replayB.pendingPlan()->changedBytes,
          "D deterministic scheduler replay identical batches and plan");

    // Bounded memory counters never exceed cap.
    check(coordinator.stagingBytesUsed() == 0u &&
              supersede.stagingBytesUsed() == 0u &&
              replayA.stagingBytesUsed() <= simple.maxStagingBytes &&
              replayA.stagingBlockCount() <= simple.maxStagingBlocks,
          "D staging counters remain bounded");
}

void testPublicationAndMigration() {
    auto fixtures = makeFixtureTrees();
    const ProgressiveSourceIdentity source = sourceFor(60u, 1u, 1u, 1u);
    ProgressiveNodeSet roots;
    check(captureRoots(fixtures, source, roots), "E roots captured");
    ProgressiveNodeSet deep = roots;
    check(expandOneParent(fixtures, source,
                          fixtures.back()->rootIdentity, deep),
          "E root expansion built");
    check(expandOneParent(
              fixtures, source,
              childIdentitiesFor(fixtures.back()->rootIdentity)[4], deep),
          "E deep set built");
    ProgressiveGpuStreamingConfig config = smallConfig();
    config.maxRetiredRepresentations = 4u;
    ProgressiveGpuStreamingCoordinator coordinator(config);
    check(coordinator.submitNodeSet(roots, source, 1u, false) ==
              ProgressiveGpuStreamingStatus::Ok,
          "E initial submit pending");
    check(coordinator.publishReady() ==
              ProgressiveGpuStreamingStatus::InvalidState &&
              !coordinator.hasPublished(),
          "E incomplete upload never visible as published");
    ProgressiveGpuStreamingResult pump;
    check(coordinator.pump(&pump) == ProgressiveGpuStreamingStatus::Ok &&
              coordinator.completeUpload(pump.submittedBatchIds.front(), true,
                                         11u) ==
                  ProgressiveGpuStreamingStatus::Ok &&
              coordinator.hasPublished() == false &&
              coordinator.pendingReadyToPublish(),
          "E complete upload remains unpublished until explicit publish");
    check(coordinator.publishReady() == ProgressiveGpuStreamingStatus::Ok &&
              coordinator.hasPublished(),
          "E explicit atomic publish succeeds");
    const std::uint64_t seqA = coordinator.publicationSequence();
    const ProgressiveVersion verA = coordinator.publishedMetadata().version;

    // Multiple frame slots referencing the old representation.
    check(coordinator.bindFrameSlot(0u, 100u) ==
                  ProgressiveGpuStreamingStatus::Ok &&
              coordinator.bindFrameSlot(1u, 101u) ==
                  ProgressiveGpuStreamingStatus::Ok &&
              coordinator.activeFrameUseCount() == 2u,
          "E two frame slots bind current representation");
    check(coordinator.submitNodeSet(deep, source, 1u, false) ==
              ProgressiveGpuStreamingStatus::Ok,
          "E incremental refinement pending");
    check(coordinator.pump(&pump) == ProgressiveGpuStreamingStatus::Ok &&
              completeAllBatches(coordinator, pump) &&
              coordinator.pendingReadyToPublish(),
          "E incremental upload complete");
    ProgressiveGpuStreamingResult publishB;
    check(coordinator.publishReady(&publishB) ==
              ProgressiveGpuStreamingStatus::Ok &&
              publishB.publications == 1u &&
              publishB.retiredCreated == 1u &&
              coordinator.publicationSequence() == seqA + 1u &&
              coordinator.retiredRepresentationCount() == 1u &&
              coordinator.publishedMetadata().version == deep.version() &&
              coordinator.publishedMetadata().sourceIdentity == source,
          "E new publication atomically replaces current and retires old");
    const auto retiredCopy = coordinator.retiredRepresentations();
    check(retiredCopy.size() == 1u &&
              retiredCopy[0].metadata.version == verA &&
              retiredCopy[0].metadata.publicationSequence == seqA &&
              retiredCopy[0].remainingFrameUses == 2u,
          "E retired entry retains exact old version/source and uses");
    // Slot 0 migrates after its use completes; slot 1 keeps old alive.
    check(coordinator.completeFrameUse(100u) ==
              ProgressiveGpuStreamingStatus::Ok &&
              coordinator.bindFrameSlot(0u, 102u) ==
                  ProgressiveGpuStreamingStatus::Ok,
          "E frame slot 0 migrates to new representation");
    check(coordinator.retiredRepresentationCount() == 1u &&
              coordinator.retiredRepresentations()[0].remainingFrameUses == 1u,
          "E old representation retained while slot 1 still references it");
    check(coordinator.completeFrameUse(101u) ==
              ProgressiveGpuStreamingStatus::Ok &&
              coordinator.bindFrameSlot(1u, 103u) ==
                  ProgressiveGpuStreamingStatus::Ok &&
              coordinator.retiredRepresentationCount() == 0u,
          "E old representation retired only after all frame slots migrate");
    check(coordinator.completeFrameUse(102u) ==
                  ProgressiveGpuStreamingStatus::Ok &&
              coordinator.completeFrameUse(103u) ==
                  ProgressiveGpuStreamingStatus::Ok &&
              coordinator.releaseFrameSlot(0u) ==
                  ProgressiveGpuStreamingStatus::Ok &&
              coordinator.releaseFrameSlot(1u) ==
                  ProgressiveGpuStreamingStatus::Ok,
          "E frame uses released cleanly");

    // Stale publication/source invalidation preserves published snapshot.
    const ProgressiveVersion currentVersion =
        coordinator.publishedMetadata().version;
    ProgressiveGpuStreamingResult invalidation;
    check(coordinator.invalidateSource(1u, 61u, &invalidation) ==
              ProgressiveGpuStreamingStatus::Ok &&
              coordinator.hasPublished() &&
              coordinator.publishedMetadata().version == currentVersion &&
              coordinator.freshBaseRequired(),
          "E source invalidation preserves published representation");
    const ProgressiveSourceIdentity freshSource = sourceFor(61u, 1u, 1u, 2u);
    ProgressiveNodeSet freshRoots;
    check(captureRoots(fixtures, freshSource, freshRoots),
          "E fresh source roots captured");
    check(coordinator.submitNodeSet(freshRoots, freshSource, 1u, false) ==
              ProgressiveGpuStreamingStatus::FreshBaseRequired,
          "E fresh-base recovery rejects non-fresh work");
    check(submitAndPublish(coordinator, freshRoots, freshSource, 1u, true),
          "E fresh-base recovery publishes new valid source");
    check(coordinator.publishedMetadata().sourceIdentity == freshSource &&
              coordinator.publishedMetadata().freshBase,
          "E fresh-base metadata marked and source updated");
    check(coordinator.releaseFrameSlot(0u) ==
                  ProgressiveGpuStreamingStatus::Ok &&
              coordinator.releaseFrameSlot(1u) ==
                  ProgressiveGpuStreamingStatus::Ok,
          "E cleanup slots ok");
}

void testRetirement() {
    auto fixtures = makeFixtureTrees();
    const ProgressiveSourceIdentity source = sourceFor(70u, 1u, 1u, 1u);
    ProgressiveNodeSet roots;
    check(captureRoots(fixtures, source, roots), "F roots captured");
    ProgressiveNodeSet deep = roots;
    check(expandOneParent(fixtures, source,
                          fixtures.back()->rootIdentity, deep) &&
              expandOneParent(
                  fixtures, source,
                  childIdentitiesFor(fixtures.back()->rootIdentity)[4],
                  deep),
          "F deep set built");
    ProgressiveGpuStreamingConfig config = smallConfig();
    config.maxRetiredRepresentations = 1u;
    ProgressiveGpuStreamingCoordinator coordinator(config);
    check(submitAndPublish(coordinator, roots, source, 1u, false),
          "F representation A published");
    check(coordinator.bindFrameSlot(0u, 200u) ==
              ProgressiveGpuStreamingStatus::Ok,
          "F slot 0 bound to A");
    check(submitAndPublish(coordinator, deep, source, 1u, false),
          "F representation B published");
    check(coordinator.retiredRepresentationCount() == 1u &&
              coordinator.retiredRepresentations()[0].remainingFrameUses ==
                  1u,
          "F A retired entry kept by active frame use");
    // Publish C while A is retired and B has an active slot => cap defers.
    check(coordinator.completeFrameUse(200u) ==
              ProgressiveGpuStreamingStatus::Ok,
          "F frame use A completed; slot descriptor still references A");
    check(coordinator.bindFrameSlot(1u, 201u) ==
              ProgressiveGpuStreamingStatus::Ok,
          "F slot 1 bound to B");
    check(coordinator.retiredRepresentationCount() == 1u,
          "F retired A still held until slot 0 rebinds");
    check(coordinator.releaseFrameSlot(0u) ==
              ProgressiveGpuStreamingStatus::Ok &&
              coordinator.retiredRepresentationCount() == 0u,
          "F slot release finalizes retired A");
    // Create another version by submitting roots fresh base (valid full repr).
    check(coordinator.submitNodeSet(roots, source, 1u, true) ==
              ProgressiveGpuStreamingStatus::Ok,
          "F publish candidate C pending");
    ProgressiveGpuStreamingResult pumpC;
    check(coordinator.pump(&pumpC) == ProgressiveGpuStreamingStatus::Ok &&
              completeAllBatches(coordinator, pumpC),
          "F candidate C upload complete");
    check(coordinator.publishReady() ==
              ProgressiveGpuStreamingStatus::Ok &&
              coordinator.retiredRepresentationCount() == 1u,
          "F B retired while referenced by slot 1");
    // Now retired cap full with B (slot1 token201 ref). Publish D while C
    // referenced by slot 2 (bind first) => cap defers.
    check(coordinator.bindFrameSlot(2u, 202u) ==
              ProgressiveGpuStreamingStatus::Ok,
          "F slot 2 binds C");
    check(coordinator.submitNodeSet(deep, source, 1u, true) ==
              ProgressiveGpuStreamingStatus::Ok,
          "F candidate D pending");
    ProgressiveGpuStreamingResult pumpD;
    check(coordinator.pump(&pumpD) == ProgressiveGpuStreamingStatus::Ok &&
              completeAllBatches(coordinator, pumpD) &&
              coordinator.pendingReadyToPublish(),
          "F candidate D upload complete but unpublished");
    ProgressiveGpuStreamingResult deferred;
    check(coordinator.publishReady(&deferred) ==
              ProgressiveGpuStreamingStatus::RetiredCapReached &&
              deferred.publicationsDeferredByRetiredCap == 1u &&
              coordinator.hasPending() &&
              coordinator.publishedTable() != nullptr &&
              coordinator.retiredRepresentationCount() == 1u,
          "F retired cap defers publication without destroying in-use resource");
    // Release slot1 / token201 frees B, then publish D succeeds.
    check(coordinator.completeFrameUse(201u) ==
                  ProgressiveGpuStreamingStatus::Ok &&
              coordinator.releaseFrameSlot(1u) ==
                  ProgressiveGpuStreamingStatus::Ok &&
              coordinator.retiredRepresentationCount() == 0u,
          "F completing/releasing B frees retired slot");
    check(coordinator.publishReady() == ProgressiveGpuStreamingStatus::Ok &&
              coordinator.publishedMetadata().version == deep.version(),
          "F deferred publication succeeds once retirement frees capacity");
    // Shutdown/reset cleanup clears all pending/retired/frame state.
    check(coordinator.completeFrameUse(202u) ==
                  ProgressiveGpuStreamingStatus::Ok &&
              coordinator.releaseFrameSlot(2u) ==
                  ProgressiveGpuStreamingStatus::Ok,
          "F frame cleanup before reset");
    coordinator.reset();
    check(!coordinator.hasPublished() && !coordinator.hasPending() &&
              coordinator.retiredRepresentationCount() == 0u &&
              coordinator.activeFrameUseCount() == 0u &&
              coordinator.boundFrameSlotCount() == 0u &&
              coordinator.stagingBytesUsed() == 0u,
          "F reset performs complete shutdown cleanup");
}

void testFailureAndRecovery() {
    auto fixtures = makeFixtureTrees();
    const ProgressiveSourceIdentity source = sourceFor(80u, 1u, 1u, 1u);
    ProgressiveNodeSet roots;
    check(captureRoots(fixtures, source, roots), "G roots captured");
    ProgressiveNodeSet deep = roots;
    check(expandOneParent(fixtures, source,
                          fixtures.back()->rootIdentity, deep) &&
              expandOneParent(
                  fixtures, source,
                  childIdentitiesFor(fixtures.back()->rootIdentity)[4],
                  deep),
          "G deep set built");
    ProgressiveGpuStreamingConfig config = smallConfig();
    ProgressiveGpuStreamingCoordinator coordinator(config);
    check(submitAndPublish(coordinator, roots, source, 1u, false),
          "G baseline representation published");
    const ProgressiveVersion baseline = coordinator.publishedMetadata().version;

    // Failure at each phase preserves published and frees staging.
    for (int phase = 0; phase < 4; ++phase) {
        check(coordinator.submitNodeSet(deep, source, 1u, phase == 1) ==
                  ProgressiveGpuStreamingStatus::Ok,
              "G submission for phase failure");
        if (phase >= 1) {
            ProgressiveGpuStreamingResult p;
            check(coordinator.pump(&p) == ProgressiveGpuStreamingStatus::Ok,
                  "G phase batch submitted");
            if (phase == 1) {
                check(coordinator.completeUpload(p.submittedBatchIds.front(),
                                                 false, 7u) ==
                          ProgressiveGpuStreamingStatus::UploadFailed,
                      "G transfer failure typed");
            } else {
                check(completeAllBatches(coordinator, p),
                      "G phase batch completed");
            }
        }
        if (phase == 2) {
            ProgressiveGpuStreamingResult inv;
            check(coordinator.invalidateSource(1u, 81u, &inv) ==
                      ProgressiveGpuStreamingStatus::Ok,
                  "G source invalidation during completed-not-published");
        } else if (phase == 3) {
            ProgressiveGpuStreamingResult cancel;
            check(coordinator.cancelPending(&cancel) ==
                      ProgressiveGpuStreamingStatus::Ok,
                  "G pending cancellation after complete");
        }
        if (phase == 0) {
            ProgressiveGpuStreamingResult inv;
            (void)coordinator.invalidateSource(1u, 82u, &inv);
        }
        check(coordinator.hasPublished() &&
                  coordinator.publishedMetadata().version == baseline &&
                  !coordinator.hasPending() &&
                  coordinator.stagingBytesUsed() == 0u,
              "G failure/invalidation at phase preserves published + frees staging");
        coordinator.reset();
        check(submitAndPublish(coordinator, roots, source, 1u, true),
              "G fresh recovery after reset");
    }

    // Recreate renderer state and publish fresh base.
    coordinator.reset();
    check(!coordinator.hasPublished() &&
              coordinator.submitNodeSet(roots, source, 3u, false) ==
                  ProgressiveGpuStreamingStatus::Ok,
          "G fresh coordinator after renderer recreation accepts full base");
    ProgressiveGpuStreamingResult recoverPump;
    check(coordinator.pump(&recoverPump) ==
              ProgressiveGpuStreamingStatus::Ok &&
              completeAllBatches(coordinator, recoverPump) &&
              coordinator.publishReady() == ProgressiveGpuStreamingStatus::Ok,
          "G recovered base publishes");

    // Source invalidation while an old representation has active frames.
    check(coordinator.bindFrameSlot(0u, 300u) ==
              ProgressiveGpuStreamingStatus::Ok,
          "G old frame active before invalidation");
    check(coordinator.submitNodeSet(deep, source, 3u, false) ==
              ProgressiveGpuStreamingStatus::Ok,
          "G pending refinement before invalidation");
    ProgressiveGpuStreamingResult pump;
    check(coordinator.pump(&pump) == ProgressiveGpuStreamingStatus::Ok,
          "G pending batch submitted before invalidation");
    ProgressiveGpuStreamingResult inv;
    check(coordinator.invalidateSource(3u, 90u, &inv) ==
              ProgressiveGpuStreamingStatus::Ok &&
              coordinator.hasPending() == false &&
              coordinator.completeFrameUse(300u) ==
                  ProgressiveGpuStreamingStatus::Ok,
          "G invalidation cancels pending while active frame still valid");
    const ProgressiveSourceIdentity fresh = sourceFor(90u, 1u, 2u, 2u);
    ProgressiveNodeSet freshRoots;
    check(captureRoots(fixtures, fresh, freshRoots), "G fresh roots");
    check(submitAndPublish(coordinator, freshRoots, fresh, 3u, true),
          "G fresh base after in-progress invalidation publishes");
    check(coordinator.completeFrameUse(300u) ==
              ProgressiveGpuStreamingStatus::InvalidArgument,
          "G completed frame token cannot complete twice");
}

void testLayerAndSemanticParity() {
    auto solidFixturesVec = std::vector<std::unique_ptr<FixtureTree>>();
    solidFixturesVec.push_back(
        makeFixtureTree(0, 0u, glm::vec3(0.0f, 0.0f, 0.0f)));
    auto waterFixturesVec = std::vector<std::unique_ptr<FixtureTree>>();
    waterFixturesVec.push_back(
        makeFixtureTree(0, 1u, glm::vec3(0.0f, 0.0f, 0.0f)));
    auto bothFixtures = makeFixtureTrees();
    const ProgressiveSourceIdentity source = sourceFor(90u, 1u, 1u, 1u);
    ProgressiveGpuStreamingConfig config = smallConfig();
    config.maxRoots = 8u;

    auto buildRootExpanded = [&](std::vector<std::unique_ptr<FixtureTree>>& fs,
                                 ProgressiveNodeSet& out) {
        ProgressiveNodeSet roots;
        if (!captureRoots(fs, source, roots)) return false;
        ProgressiveNodeSet current = roots;
        for (const auto& fixture : fs) {
            ProgressiveRepresentationController controller(current, source);
            const std::array<WorkIdentity, 8> childIds =
                childIdentitiesFor(fixture->rootIdentity);
            ProgressiveChildGroup group;
            std::vector<ProgressiveNode> childNodes;
            if (ProgressiveOctreeCapture::captureDirectChildrenAtPath(
                    *fixture->tree, {}, fixture->rootIdentity, childIds,
                    source, group, childNodes) != ProgressiveStatus::Ok)
                return false;
            if (controller.stageRefinement(fixture->rootIdentity, group,
                                           childNodes, source) !=
                    ProgressiveStatus::Ok ||
                controller.evaluateEligibility(source) !=
                    ProgressiveStatus::Ok ||
                controller.commit(source) != ProgressiveStatus::Ok)
                return false;
            current = controller.current();
        }
        out = current;
        return out.initialized();
    };

    for (int mode = 0; mode < 3; ++mode) {
        std::vector<std::unique_ptr<FixtureTree>>* fs = &bothFixtures;
        if (mode == 0) fs = &solidFixturesVec;
        if (mode == 1) fs = &waterFixturesVec;
        ProgressiveNodeSet set;
        check(buildRootExpanded(*fs, set), "H layer root expansion built");
        OctreeRaymarchTable expected;
        check(buildTable(set, config, expected), "H expected table built");
        ProgressiveGpuStreamingCoordinator coordinator(config);
        check(submitAndPublish(coordinator, set, source, 1u, false),
              "H layer table published through streaming coordinator");
        check(coordinator.hasPublished() &&
                  tableBytesEqual(*coordinator.publishedTable(), expected) &&
                  ProgressiveTableParity::compare(*coordinator.publishedTable(),
                                                  expected)
                      .equal,
              "H published table bytes/semantics equal fresh full build");
        const OctreeRaymarchTable& table = *coordinator.publishedTable();
        if (mode == 0) {
            check(table.layerRoots.size() == 1u &&
                      table.layerRoots[0].kind == 0u &&
                      table.layerRoots[0].layerId == 0,
                  "H solid-only root kind 0");
        } else if (mode == 1) {
            check(table.layerRoots.size() == 1u &&
                      table.layerRoots[0].kind == 1u &&
                      table.layerRoots[0].layerId == 0,
                  "H water-only root kind 1");
        } else {
            check(table.layerRoots.size() == 2u &&
                      table.layerRoots[0].kind == 0u &&
                      table.layerRoots[1].kind == 1u &&
                      table.layerRoots[0].surfaceMin ==
                          expected.layerRoots[0].surfaceMin &&
                      table.layerRoots[1].surfaceMax ==
                          expected.layerRoots[1].surfaceMax,
                  "H combined solid+water roots/bounds exact");
        }
        if (!table.nodes.empty()) {
            const OctreeRaymarchNode& rootNode = table.nodes[0];
            const float childMaskFloat = rootNode.hsv1.w;
            const std::uint32_t childMask =
                static_cast<std::uint32_t>(childMaskFloat + 0.5f);
            const std::uint32_t flags =
                static_cast<std::uint32_t>(rootNode.meta.w);
            check((flags & OctreeRaymarchTable::FLAG_LEAF) == 0u &&
                      childMask == 0x33u,
                  "H root child mask/meta matches exact fixture layout");
            const std::uint32_t emptyCode =
                (flags >> (OctreeRaymarchTable::CHILD_TYPE_SHIFT + 3 * 2)) & 3u;
            const std::uint32_t solidCode =
                (flags >> (OctreeRaymarchTable::CHILD_TYPE_SHIFT + 2 * 2)) & 3u;
            check(emptyCode == static_cast<std::uint32_t>(SpaceType::Empty) &&
                      solidCode ==
                          static_cast<std::uint32_t>(SpaceType::Solid),
                  "H non-surface Empty/Solid child encoding exact");
            check(table.layerProceduralBrushes ==
                      expected.layerProceduralBrushes &&
                      table.activeProceduralBrushes ==
                          expected.activeProceduralBrushes,
                  "H brush provenance metadata preserved");
        }
    }
}

}  // namespace

int main() {
    testVersionAndSource();
    testUploadPlanning();
    testMirrorAndParity();
    testSchedulerBudgets();
    testPublicationAndMigration();
    testRetirement();
    testFailureAndRecovery();
    testLayerAndSemanticParity();
    std::printf("progressive_gpu_streaming_test: %d checks, %d failures, %s\n",
                checks, failures, failures == 0 ? "PASS" : "FAIL");
    return failures == 0 ? 0 : 1;
}
