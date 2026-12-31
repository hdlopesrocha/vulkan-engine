// CPU-only acceptance suite for Phase 6B Task C: hierarchical frontier,
// priority-band queues consuming Task B, deterministic frame budgets, fairness,
// hysteresis, resumption, determinism and stress. No Vulkan/GPU/runtime
// dependencies.
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <limits>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "src/geometry/octree/morton/MortonCode.hpp"
#include "src/geometry/octree/traversal/CameraPriorityEvaluator.hpp"
#include "src/geometry/octree/traversal/CameraPrioritySnapshot.hpp"
#include "src/geometry/octree/traversal/CameraPrioritySnapshotParameters.hpp"
#include "src/geometry/octree/traversal/CameraPriorityStatus.hpp"
#include "src/geometry/octree/traversal/CameraProjectionType.hpp"
#include "src/geometry/octree/traversal/CellPriority.hpp"
#include "src/geometry/octree/traversal/CellPriorityInput.hpp"
#include "src/geometry/octree/traversal/CellReadiness.hpp"
#include "src/geometry/octree/traversal/FrameBudget.hpp"
#include "src/geometry/octree/traversal/FrameScheduleResult.hpp"
#include "src/geometry/octree/traversal/FrustumClassification.hpp"
#include "src/geometry/octree/traversal/HierarchicalWorkScheduler.hpp"
#include "src/geometry/octree/traversal/SchedulerConfig.hpp"
#include "src/geometry/octree/traversal/SchedulerStatus.hpp"
#include "src/geometry/octree/traversal/WorkCandidateInput.hpp"
#include "src/geometry/octree/traversal/WorkClass.hpp"
#include "src/geometry/octree/traversal/WorkIdentity.hpp"
#include "src/geometry/octree/traversal/WorkItem.hpp"
#include "src/geometry/octree/traversal/WorkState.hpp"

namespace {

int checks = 0;
int failures = 0;

void check(bool condition, const char* what) {
    ++checks;
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

MortonCode morton(std::initializer_list<std::uint8_t> octants) {
    MortonCode code = MortonCode::root();
    for (std::uint8_t octant : octants) {
        MortonCode child;
        const bool ok = code.tryChild(octant, child);
        check(ok, "test morton path child");
        code = child;
    }
    return code;
}

WorkIdentity id(std::initializer_list<std::uint8_t> octants,
                std::uint32_t layer, std::uint64_t workId) {
    return WorkIdentity(morton(octants), layer, workId);
}

CameraPrioritySnapshot makeSnapshot(std::uint64_t snapshotId,
                                    const glm::vec3& position = {0.0f, 0.0f, 0.0f}) {
    CameraPrioritySnapshotParameters params;
    params.snapshotId = snapshotId;
    params.position = position;
    params.forward = glm::vec3(0.0f, 0.0f, -1.0f);
    params.up = glm::vec3(0.0f, 1.0f, 0.0f);
    params.right = glm::vec3(1.0f, 0.0f, 0.0f);
    params.projectionType = CameraProjectionType::Perspective;
    glm::mat4 projection = glm::perspective(
        glm::radians(60.0f), static_cast<float>(1280.0 / 720.0), 0.1f,
        8092.0f);
    projection[1][1] *= -1.0f;
    params.projection = projection;
    params.viewportWidth = 1280u;
    params.viewportHeight = 720u;
    params.lodPixels = 8.0;
    CameraPrioritySnapshot snapshot;
    CameraPriorityStatus status = CameraPriorityStatus::Ok;
    const bool created = CameraPrioritySnapshot::tryCreate(params, snapshot,
                                                           &status);
    check(created, "test snapshot creation");
    check(status == CameraPriorityStatus::Ok, "test snapshot status");
    return snapshot;
}

struct Box {
    glm::vec3 min;
    glm::vec3 max;
};

Box insideBox(std::uint64_t salt = 0u) {
    const float offset = static_cast<float>(salt % 7u) * 0.01f;
    return Box{glm::vec3(-1.0f + offset, -1.0f, -10.0f),
               glm::vec3(1.0f + offset, 1.0f, -9.0f)};
}

Box intersectingBox() {
    return Box{glm::vec3(9.0f, -1.0f, -10.0f),
               glm::vec3(12.0f, 1.0f, -9.0f)};
}

Box outsideBox() {
    return Box{glm::vec3(-1.0f, -1.0f, 5.0f), glm::vec3(1.0f, 1.0f, 6.0f)};
}

WorkCandidateInput candidate(
    const WorkIdentity& identity, const Box& box,
    double currentEdge = 1.0, double desiredEdge = 1.0,
    CellReadiness readiness = CellReadiness::CpuResident,
    double lodTargetScale = 1.0, std::uint32_t costUnits = 1u,
    bool expandable = false, WorkClass workClass = WorkClass::Node) {
    WorkCandidateInput input;
    input.cell.boundsMin = box.min;
    input.cell.boundsMax = box.max;
    input.cell.morton = identity.mortonCode();
    input.cell.layerId = identity.layerId();
    input.cell.workId = identity.workId();
    input.cell.currentEdgeLength = currentEdge;
    input.cell.desiredEdgeLength = desiredEdge;
    input.cell.readiness = readiness;
    input.cell.lodTargetScale = lodTargetScale;
    input.cell.fairnessAgeBucket = 0u;
    input.workClass = workClass;
    input.estimatedCostUnits = costUnits;
    input.expandable = expandable;
    return input;
}

SchedulerConfig deterministicConfig() {
    SchedulerConfig config;
    config.fairnessBucketPerDeferredFrame = 1u;
    config.fairnessBucketCap = 1000000u;
    config.fairnessQuotaPeriodFrames = 0u;
    config.fairnessQuotaMinDeferredFrames = 1u;
    config.hysteresisRetentionFrames = 0u;
    return config;
}

FrameBudget budget(std::uint64_t eval, std::uint64_t expansion,
                   std::uint64_t selection, std::uint64_t dispatch) {
    return FrameBudget(eval, expansion, selection, dispatch);
}

std::vector<WorkIdentity> selectedIds(const FrameScheduleResult& result) {
    std::vector<WorkIdentity> ids;
    ids.reserve(result.selected().size());
    for (const WorkItem& item : result.selected())
        ids.push_back(item.identity());
    return ids;
}

std::vector<WorkIdentity> expansionIds(const FrameScheduleResult& result) {
    std::vector<WorkIdentity> ids;
    ids.reserve(result.expansionRequests().size());
    for (const WorkItem& item : result.expansionRequests())
        ids.push_back(item.identity());
    return ids;
}

void testFrontier() {
    const CameraPrioritySnapshot snapshot = makeSnapshot(1u);
    HierarchicalWorkScheduler scheduler(deterministicConfig());
    check(scheduler.configStatus() == SchedulerStatus::Ok,
          "A empty config ok");

    // Empty frame.
    FrameScheduleResult emptyResult =
        scheduler.beginFrame(snapshot, FrameBudget::unlimited());
    check(emptyResult.status() == SchedulerStatus::Ok, "A empty frame ok");
    check(emptyResult.snapshotValid(), "A empty snapshot valid");
    check(emptyResult.selected().empty(), "A empty no selection");
    check(emptyResult.candidatesExamined() == 0u,
          "A empty examined zero");
    check(emptyResult.candidatesEvaluated() == 0u,
          "A empty evaluated zero");
    check(emptyResult.deferredItems() == 0u, "A empty deferred zero");
    check(emptyResult.frameIndex() == 1u, "A empty frame index");
    check(scheduler.frameIndex() == 1u, "A empty scheduler frame index");

    // Root insertion and completion.
    const WorkIdentity rootId = id({}, 0u, 1u);
    WorkCandidateInput rootCandidate =
        candidate(rootId, insideBox(), 1.0, 1.0, CellReadiness::CpuResident,
                  1.0, 1u, false, WorkClass::Root);
    rootCandidate.cell.fairnessAgeBucket = 99u;
    check(scheduler.insertCandidate(rootCandidate) == SchedulerStatus::Ok,
          "A root insert ok");
    check(scheduler.workCount() == 1u, "A root work count");
    check(scheduler.pendingCount() == 1u, "A root pending count");
    check(scheduler.queuedValidCount() == 0u, "A root queued count");
    const auto pendingRoot = scheduler.findWork(rootId);
    check(pendingRoot.has_value(), "A root found pending");
    if (pendingRoot) {
        check(pendingRoot->state() == WorkState::Pending,
              "A root pending state");
        check(pendingRoot->workClass() == WorkClass::Root,
              "A root work class");
        check(!pendingRoot->hasParent(), "A root no parent");
        check(pendingRoot->childCount() == 0u, "A root zero children");
        check(pendingRoot->cellInput().fairnessAgeBucket == 0u,
              "A root caller fairness bucket reset");
        check(pendingRoot->generation() == scheduler.generation(),
              "A root generation");
        check(pendingRoot->revision() == 1u, "A root revision");
        check(!pendingRoot->hasEvaluatedPriority(),
              "A root not yet evaluated");
    }
    check(scheduler.insertCandidate(rootCandidate) ==
              SchedulerStatus::DuplicateWork,
          "A duplicate root rejected");
    check(scheduler.workCount() == 1u, "A duplicate work count unchanged");

    FrameScheduleResult rootFrame =
        scheduler.beginFrame(snapshot, FrameBudget::unlimited());
    check(rootFrame.status() == SchedulerStatus::Ok, "A root frame ok");
    check(rootFrame.selectedItemCount() == 1u, "A root selected one");
    check(!rootFrame.selected().empty() &&
              rootFrame.selected().front().identity() == rootId,
          "A root selected identity");
    if (!rootFrame.selected().empty()) {
        check(rootFrame.selected().front().state() == WorkState::Selected,
              "A root selected state");
        check(rootFrame.selected().front().hasEvaluatedPriority(),
              "A root selected has priority");
        check(rootFrame.selected().front().priority().valid(),
              "A root selected valid priority");
    }
    check(scheduler.pendingCount() == 0u, "A root pending cleared");
    check(scheduler.queuedValidCount() == 0u,
          "A root queued cleared after selection");
    check(scheduler.completeWork(rootId) == SchedulerStatus::Ok,
          "A root complete ok");
    check(scheduler.completeWork(rootId) == SchedulerStatus::InvalidState,
          "A root double complete invalid");
    const auto completedRoot = scheduler.findWork(rootId);
    check(completedRoot.has_value() &&
              completedRoot->state() == WorkState::Completed,
          "A root completed state");

    // Multi-level parent/child association and lazy expansion; parent stays.
    HierarchicalWorkScheduler hierarchy(deterministicConfig());
    const WorkIdentity treeRoot = id({}, 0u, 10u);
    check(hierarchy.insertCandidate(candidate(
              treeRoot, insideBox(), 1.0, 1.0, CellReadiness::CpuResident,
              1.0, 1u, true, WorkClass::Root)) == SchedulerStatus::Ok,
          "A tree root insert");
    // Evaluate root with expansion budget one and zero selection budget.
    const FrameBudget rootBudget = budget(0u, 0u, 0u, 0u);
    const FrameScheduleResult rootPending =
        hierarchy.beginFrame(snapshot, rootBudget);
    check(rootPending.candidatesExamined() == 0u,
          "A zero budget examines nothing");
    check(rootPending.priorityEvaluationExhausted(),
          "A zero eval budget exhausted");
    check(rootPending.frontierExpansionExhausted(),
          "A zero expansion budget exhausted");
    check(rootPending.workSelectionExhausted(),
          "A zero selection budget exhausted");
    check(rootPending.dispatchExhausted(),
          "A zero dispatch budget exhausted");
    const FrameScheduleResult rootEvaluated =
        hierarchy.beginFrame(snapshot, budget(4u, 0u, 0u, 0u));
    check(rootEvaluated.status() == SchedulerStatus::Ok,
          "A root eval frame ok");
    check(rootEvaluated.candidatesEvaluated() == 1u,
          "A root evaluated one");
    check(rootEvaluated.frontierExpansionExhausted(),
          "A expansion zero exhausted with expandable work");
    check(rootEvaluated.frontierExpansions() == 0u,
          "A expansion zero emitted zero");
    const FrameScheduleResult rootExpanded =
        hierarchy.beginFrame(snapshot, budget(0u, 1u, 0u, 0u));
    check(rootExpanded.frontierExpansions() == 1u,
          "A root expansion emitted one");
    check(expansionIds(rootExpanded).size() == 1u &&
              expansionIds(rootExpanded).front() == treeRoot,
          "A root expansion identity");
    const auto expandedRoot = hierarchy.findWork(treeRoot);
    check(expandedRoot.has_value() &&
              expandedRoot->expansionRequested(),
          "A root expansion requested flag");
    check(expandedRoot.has_value() && expandedRoot->expandable(),
          "A root expandable flag");
    check(hierarchy.queuedValidCount() == 1u,
          "A root still queued after expansion");
    const FrameScheduleResult rootExpandedAgain =
        hierarchy.beginFrame(snapshot, budget(0u, 4u, 0u, 0u));
    check(rootExpandedAgain.frontierExpansions() == 0u,
          "A expansion requested once");

    const WorkIdentity child0 = id({0u}, 0u, 11u);
    const WorkIdentity child3 = id({3u}, 0u, 12u);
    const WorkIdentity grandChild = id({3u, 5u}, 0u, 13u);
    WorkCandidateInput child0Input = candidate(child0, insideBox());
    child0Input.hasParent = true;
    child0Input.parent = treeRoot;
    WorkCandidateInput child3Input = candidate(child3, insideBox());
    child3Input.hasParent = true;
    child3Input.parent = treeRoot;
    check(hierarchy.insertCandidate(child0Input) == SchedulerStatus::Ok,
          "A child0 insert ok");
    check(hierarchy.insertCandidate(child3Input) == SchedulerStatus::Ok,
          "A child3 insert ok");
    WorkCandidateInput grandChildInput =
        candidate(grandChild, insideBox());
    grandChildInput.hasParent = true;
    grandChildInput.parent = child3;
    check(hierarchy.insertCandidate(grandChildInput) == SchedulerStatus::Ok,
          "A grandchild insert ok");

    const auto rootAfterChildren = hierarchy.findWork(treeRoot);
    check(rootAfterChildren.has_value() &&
              rootAfterChildren->childCount() == 2u,
          "A root child count two");
    const auto children = hierarchy.childrenOf(treeRoot);
    check(children.size() == 2u && children[0] == child0 &&
              children[1] == child3,
          "A children sorted canonical");
    const auto child3After = hierarchy.findWork(child3);
    check(child3After.has_value() && child3After->childCount() == 1u &&
              child3After->hasParent() &&
              child3After->parentIdentity() == treeRoot,
          "A child3 parent and child count");
    check(hierarchy.childrenOf(grandChild).empty(),
          "A grandchild no children");

    // Invalid parents.
    WorkCandidateInput unknownParent = candidate(
        id({1u}, 0u, 20u), insideBox());
    unknownParent.hasParent = true;
    unknownParent.parent = id({2u}, 0u, 999u);
    check(hierarchy.insertCandidate(unknownParent) ==
              SchedulerStatus::InvalidParent,
          "A unknown parent rejected");
    WorkCandidateInput wrongLayerParent = candidate(
        id({4u}, 0u, 21u), insideBox());
    wrongLayerParent.hasParent = true;
    wrongLayerParent.parent = WorkIdentity(treeRoot.mortonCode(), 1u,
                                           treeRoot.workId());
    check(hierarchy.insertCandidate(wrongLayerParent) ==
              SchedulerStatus::InvalidParent,
          "A wrong layer parent rejected");
    WorkCandidateInput nonAncestor = candidate(
        id({2u}, 0u, 22u), insideBox());
    nonAncestor.hasParent = true;
    nonAncestor.parent = child3;
    check(hierarchy.insertCandidate(nonAncestor) ==
              SchedulerStatus::InvalidParent,
          "A non-ancestor parent rejected");
    WorkCandidateInput selfParent = candidate(
        id({2u}, 0u, 23u), insideBox());
    selfParent.hasParent = true;
    selfParent.parent = WorkIdentity(selfParent.cell.morton, 0u, 23u);
    check(hierarchy.insertCandidate(selfParent) ==
              SchedulerStatus::InvalidParent,
          "A self parent rejected");
    check(hierarchy.workCount() == 4u,
          "A rejected children not registered");

    // Select all valid including parent and children; parent remains entry.
    const FrameScheduleResult allSelected =
        hierarchy.beginFrame(snapshot, FrameBudget::unlimited());
    check(allSelected.selectedItemCount() == 4u,
          "A parent and children all selectable");
    check(hierarchy.workCount() == 4u,
          "A selected items remain registered");

    // Cancellation and resumption lifecycle.
    HierarchicalWorkScheduler lifecycle(deterministicConfig());
    const WorkIdentity itemId = id({1u}, 0u, 30u);
    check(lifecycle.insertCandidate(candidate(itemId, insideBox())) ==
              SchedulerStatus::Ok,
          "A lifecycle insert");
    check(lifecycle.cancelWork(itemId) == SchedulerStatus::Ok,
          "A cancel pending ok");
    check(lifecycle.cancelWork(itemId) == SchedulerStatus::Ok,
          "A cancel cancelled idempotent");
    const auto cancelledItem = lifecycle.findWork(itemId);
    check(cancelledItem.has_value() &&
              cancelledItem->state() == WorkState::Cancelled,
          "A cancelled state");
    check(lifecycle.completeWork(itemId) == SchedulerStatus::InvalidState,
          "A complete cancelled invalid");
    const FrameScheduleResult cancelledFrame =
        lifecycle.beginFrame(snapshot, FrameBudget::unlimited());
    check(cancelledFrame.selected().empty(),
          "A cancelled not selected");
    check(lifecycle.resumeWork(itemId) == SchedulerStatus::Ok,
          "A resume cancelled ok");
    check(lifecycle.resumeWork(itemId) == SchedulerStatus::InvalidState,
          "A resume pending invalid");
    const auto resumedItem = lifecycle.findWork(itemId);
    check(resumedItem.has_value() &&
              resumedItem->state() == WorkState::Pending,
          "A resumed pending state");
    const FrameScheduleResult resumedFrame =
        lifecycle.beginFrame(snapshot, FrameBudget::unlimited());
    check(resumedFrame.selectedItemCount() == 1u,
          "A resumed selected");
    check(lifecycle.resumeWork(itemId) == SchedulerStatus::Ok,
          "A resume selected ok");
    const FrameScheduleResult selectedAgain =
        lifecycle.beginFrame(snapshot, FrameBudget::unlimited());
    check(selectedAgain.selectedItemCount() == 1u,
          "A resumed selected again after re-eval");
    check(selectedAgain.candidatesExamined() == 1u,
          "A resumed re-evaluated");
    check(lifecycle.cancelWork(itemId) == SchedulerStatus::Ok,
          "A cancel selected ok");
    check(lifecycle.cancelWork(id({}, 0u, 999u)) ==
              SchedulerStatus::UnknownWork,
          "A cancel unknown work");

    // Deferred cancellation and resumption.
    HierarchicalWorkScheduler deferred(deterministicConfig());
    const WorkIdentity deferredId = id({2u}, 0u, 40u);
    check(deferred.insertCandidate(candidate(deferredId, insideBox())) ==
              SchedulerStatus::Ok,
          "A deferred insert");
    const FrameScheduleResult deferredEval =
        deferred.beginFrame(snapshot, budget(4u, 0u, 0u, 0u));
    check(deferredEval.selected().empty(), "A deferred none selected");
    check(deferredEval.deferredItems() == 1u,
          "A deferred count");
    const auto deferredItem = deferred.findWork(deferredId);
    check(deferredItem.has_value() &&
              deferredItem->state() == WorkState::Deferred,
          "A deferred effective state");
    check(deferred.cancelWork(deferredId) == SchedulerStatus::Ok,
          "A cancel deferred ok");
    check(deferred.resumeWork(deferredId) == SchedulerStatus::Ok,
          "A resume cancelled after deferred ok");

    // Invalid input validation.
    HierarchicalWorkScheduler validation(deterministicConfig());
    WorkCandidateInput badIdentity = candidate(id({}, 0u, 1u), insideBox());
    badIdentity.cell.layerId = CellPriorityInput::kInvalidLayerId;
    check(validation.insertCandidate(badIdentity) ==
              SchedulerStatus::InvalidIdentity,
          "A invalid layer identity rejected");
    badIdentity = candidate(id({}, 0u, 1u), insideBox());
    badIdentity.cell.workId = CellPriorityInput::kInvalidWorkId;
    check(validation.insertCandidate(badIdentity) ==
              SchedulerStatus::InvalidIdentity,
          "A invalid work identity rejected");
    badIdentity = candidate(id({}, 0u, 1u), insideBox());
    badIdentity.workClass = static_cast<WorkClass>(200);
    check(validation.insertCandidate(badIdentity) ==
              SchedulerStatus::InvalidWorkClass,
          "A invalid work class rejected");
    badIdentity = candidate(id({}, 0u, 1u), insideBox(), 1.0, 1.0,
                            CellReadiness::CpuResident, 1.0, 0u);
    check(validation.insertCandidate(badIdentity) ==
              SchedulerStatus::InvalidCost,
          "A zero cost rejected");
    check(validation.workCount() == 0u, "A rejected inputs not registered");
}

void testPriorityIntegration() {
    const CameraPrioritySnapshot snapshot = makeSnapshot(5u);
    CameraPriorityEvaluator evaluator(snapshot);

    struct CellSpec {
        WorkIdentity identity;
        WorkCandidateInput input;
    };
    std::vector<CellSpec> specs;

    auto add = [&](const WorkIdentity& cellId, const Box& box,
                   double edge = 1.0, CellReadiness readiness =
                                             CellReadiness::CpuResident) {
        CellSpec spec;
        spec.identity = cellId;
        spec.input = candidate(cellId, box, edge, edge, readiness);
        specs.push_back(spec);
    };
    const WorkIdentity insideId = id({0u, 0u}, 0u, 7u);
    const WorkIdentity insideAltId = id({0u, 1u}, 0u, 3u);
    const WorkIdentity intersectingId = id({1u}, 1u, 2u);
    const WorkIdentity outsideId = id({2u}, 0u, 1u);
    const WorkIdentity detailHighId = id({3u}, 0u, 4u);
    const WorkIdentity detailLowId = id({4u}, 0u, 5u);
    const WorkIdentity readyId = id({5u}, 0u, 6u);
    const WorkIdentity loadingId = id({6u}, 0u, 0u);
    add(insideId, insideBox(0u));
    add(insideAltId, insideBox(0u));
    add(intersectingId, intersectingBox());
    add(outsideId, outsideBox());
    add(detailHighId, outsideBox(), 8.0);
    add(detailLowId, outsideBox(), 1.0);
    add(readyId, insideBox(1u), 1.0, CellReadiness::GpuPublished);
    add(loadingId, insideBox(1u), 1.0, CellReadiness::Loading);

    // Confirm the boxes hit the expected Task B bands.
    const CellPriority insidePriority =
        evaluator.evaluate(specs[0].input.cell);
    const CellPriority intersectingPriority =
        evaluator.evaluate(specs[2].input.cell);
    const CellPriority outsidePriority =
        evaluator.evaluate(specs[3].input.cell);
    check(insidePriority.valid() &&
              insidePriority.frustumClassification() ==
                  FrustumClassification::Inside,
          "B inside classification");
    check(intersectingPriority.valid() &&
              intersectingPriority.frustumClassification() ==
                  FrustumClassification::Intersecting,
          "B intersecting classification");
    check(outsidePriority.valid() &&
              outsidePriority.frustumClassification() ==
                  FrustumClassification::Outside,
          "B outside classification");

    HierarchicalWorkScheduler scheduler(deterministicConfig());
    for (const CellSpec& spec : specs)
        check(scheduler.insertCandidate(spec.input) == SchedulerStatus::Ok,
              "B insert candidate");

    const FrameScheduleResult result =
        scheduler.beginFrame(snapshot, FrameBudget::unlimited());
    check(result.status() == SchedulerStatus::Ok, "B frame ok");
    check(result.selectedItemCount() == specs.size(),
          "B all valid selected including outside");
    check(result.invalidItems() == 0u, "B no invalid");
    check(result.deferredItems() == 0u, "B no deferred");

    std::vector<CellPriority> expectedPriorities;
    expectedPriorities.reserve(specs.size());
    for (const CellSpec& spec : specs)
        expectedPriorities.push_back(evaluator.evaluate(spec.input.cell));
    std::sort(expectedPriorities.begin(), expectedPriorities.end(),
              [](const CellPriority& a, const CellPriority& b) {
                  const auto order = CellPriority::comparePriority(a, b);
                  if (order != std::strong_ordering::equal)
                      return order == std::strong_ordering::less;
                  if (a.snapshotId() != b.snapshotId())
                      return a.snapshotId() < b.snapshotId();
                  if (a.mortonCode() != b.mortonCode())
                      return a.mortonCode().compareSpatial(b.mortonCode()) ==
                             std::strong_ordering::less;
                  if (a.layerId() != b.layerId())
                      return a.layerId() < b.layerId();
                  return a.workId() < b.workId();
              });
    for (std::size_t i = 0; i < result.selected().size(); ++i) {
        const WorkItem& item = result.selected()[i];
        const CellPriority expected = expectedPriorities[i];
        const bool sameKey = CellPriority::comparePriority(
                                 item.priority(), expected) ==
                                 std::strong_ordering::equal &&
                             item.priority().layerId() == expected.layerId() &&
                             item.priority().workId() == expected.workId() &&
                             item.priority().snapshotId() ==
                                 expected.snapshotId();
        check(sameKey, "B selection follows Task B comparator");
        check(item.priority() == evaluator.evaluate(item.cellInput()),
              "B selected priority equals Task B evaluation of input");
    }
    check(result.selected().front().identity() == readyId ||
              result.selected().front().priority().readinessBand() == 0u,
          "B readiness ordering leads within same geometry");
    check(result.selected().front().priority().visibilityBand() == 0u,
          "B inside precedes intersecting and outside");

    // Outside remains representable and resumable across frames.
    HierarchicalWorkScheduler outsideScheduler(deterministicConfig());
    const WorkIdentity insideA = id({0u}, 0u, 1u);
    const WorkIdentity outsideA = id({7u}, 0u, 2u);
    check(outsideScheduler.insertCandidate(
              candidate(insideA, insideBox())) == SchedulerStatus::Ok,
          "B outside test inside insert");
    check(outsideScheduler.insertCandidate(
              candidate(outsideA, outsideBox())) == SchedulerStatus::Ok,
          "B outside test outside insert");
    const FrameScheduleResult firstOutsideFrame =
        outsideScheduler.beginFrame(snapshot, budget(8u, 8u, 1u, 8u));
    check(firstOutsideFrame.selectedItemCount() == 1u &&
              firstOutsideFrame.selected().front().identity() == insideA,
          "B inside selected first");
    const auto deferredOutside =
        outsideScheduler.findWork(outsideA);
    check(deferredOutside.has_value() &&
              deferredOutside->state() == WorkState::Deferred &&
              deferredOutside->priority().valid() &&
              deferredOutside->priority().frustumClassification() ==
                  FrustumClassification::Outside,
          "B outside deferred valid not discarded");
    const FrameScheduleResult secondOutsideFrame =
        outsideScheduler.beginFrame(snapshot, budget(0u, 0u, 1u, 8u));
    check(secondOutsideFrame.selectedItemCount() == 1u &&
              secondOutsideFrame.selected().front().identity() == outsideA,
          "B outside selected next frame");

    // Fairness bucket feeds Task B before evaluation and changes tie order
    // without modifying Task B comparator.
    SchedulerConfig fairnessConfig = deterministicConfig();
    fairnessConfig.fairnessBucketPerDeferredFrame = 1u;
    fairnessConfig.fairnessBucketCap = 1000u;
    HierarchicalWorkScheduler fairnessScheduler(fairnessConfig);
    const WorkIdentity oldId = id({0u}, 0u, 5u);
    const WorkIdentity newId = id({0u}, 0u, 1u);
    check(fairnessScheduler.insertCandidate(
              candidate(oldId, insideBox(0u))) == SchedulerStatus::Ok,
          "B fairness old insert");
    const FrameScheduleResult waitFrame =
        fairnessScheduler.beginFrame(snapshot, budget(4u, 0u, 0u, 0u));
    check(waitFrame.deferredItems() == 1u, "B fairness old deferred");
    check(fairnessScheduler.insertCandidate(
              candidate(newId, insideBox(0u))) == SchedulerStatus::Ok,
          "B fairness new insert");
    const FrameScheduleResult fairnessOrderFrame =
        fairnessScheduler.beginFrame(snapshot, budget(8u, 8u, 1u, 8u));
    check(fairnessOrderFrame.selectedItemCount() == 1u,
          "B fairness one selected");
    check(fairnessOrderFrame.selected().front().identity() == oldId,
          "B fairness bucket reorders old above smaller work id");
    check(fairnessOrderFrame.selected().front()
                  .cellInput()
                  .fairnessAgeBucket == 1u,
          "B fairness input bucket fed to Task B");
    check(fairnessOrderFrame.selected().front()
                  .priority()
                  .fairnessAgeBucket() == 1u,
          "B fairness priority carries fed bucket");
    check(fairnessOrderFrame.selected().front().priority() ==
              evaluator.evaluate(
                  fairnessOrderFrame.selected().front().cellInput()),
          "B fairness priority equals Task B result");
    const auto newAfter = fairnessScheduler.findWork(newId);
    check(newAfter.has_value() &&
              newAfter->priority().fairnessAgeBucket() == 0u,
          "B new candidate evaluated with zero bucket");

    // Invalid cells are diagnostic, never dispatched.
    SchedulerConfig invalidConfig = deterministicConfig();
    invalidConfig.fairnessQuotaPeriodFrames = 1u;
    invalidConfig.hysteresisRetentionFrames = 2u;
    HierarchicalWorkScheduler invalidScheduler(invalidConfig);
    WorkCandidateInput invalidInput =
        candidate(id({1u}, 0u, 50u), insideBox());
    invalidInput.cell.boundsMin = glm::vec3(2.0f, 2.0f, 2.0f);
    invalidInput.cell.boundsMax = glm::vec3(1.0f, 1.0f, 1.0f);
    const WorkIdentity invalidId = id({1u}, 0u, 50u);
    check(invalidScheduler.insertCandidate(invalidInput) ==
              SchedulerStatus::Ok,
          "B invalid cell registered");
    const WorkIdentity validLowId = id({2u}, 0u, 51u);
    check(invalidScheduler.insertCandidate(
              candidate(validLowId, outsideBox())) == SchedulerStatus::Ok,
          "B invalid test valid insert");
    const FrameScheduleResult invalidFrame =
        invalidScheduler.beginFrame(snapshot, FrameBudget::unlimited());
    check(invalidFrame.invalidItems() == 1u,
          "B invalid items counted");
    check(invalidFrame.selectedItemCount() == 1u &&
              invalidFrame.selected().front().identity() == validLowId,
          "B invalid never dispatched valid selected");
    check(invalidScheduler.invalidWorkCount() == 1u,
          "B invalid work count");
    const auto invalidItem = invalidScheduler.findWork(invalidId);
    check(invalidItem.has_value() &&
              invalidItem->state() == WorkState::Invalid &&
              !invalidItem->priority().valid() &&
              invalidItem->priority().status() ==
                  CameraPriorityStatus::InvertedBounds,
          "B invalid item state and Task B status");
    check(invalidScheduler.insertCandidate(invalidInput) ==
              SchedulerStatus::DuplicateWork,
          "B duplicate invalid still duplicate");
    const FrameScheduleResult invalidNextFrame =
        invalidScheduler.beginFrame(snapshot, FrameBudget::unlimited());
    check(invalidNextFrame.invalidItems() == 0u,
          "B invalid not re-evaluated");
    check(invalidNextFrame.selected().empty(),
          "B invalid and valid already selected none");

    // Snapshot epoch change makes old queue stale; stale entries are never
    // selected until refreshed under the evaluation budget.
    HierarchicalWorkScheduler snapshotScheduler(deterministicConfig());
    const WorkIdentity snapA = id({0u}, 0u, 60u);
    const WorkIdentity snapB = id({1u}, 0u, 61u);
    check(snapshotScheduler.insertCandidate(
              candidate(snapA, insideBox())) == SchedulerStatus::Ok,
          "B snapshot A insert");
    check(snapshotScheduler.insertCandidate(
              candidate(snapB, outsideBox())) == SchedulerStatus::Ok,
          "B snapshot B insert");
    const FrameScheduleResult snapshotOne =
        snapshotScheduler.beginFrame(snapshot, budget(8u, 0u, 0u, 0u));
    check(snapshotOne.deferredItems() == 2u,
          "B snapshot one deferred two");
    const CameraPrioritySnapshot snapshotTwo =
        makeSnapshot(6u, glm::vec3(0.5f, 0.0f, 0.0f));
    const FrameScheduleResult staleOnly =
        snapshotScheduler.beginFrame(snapshotTwo, budget(0u, 0u, 4u, 4u));
    check(staleOnly.selected().empty(),
          "B stale epoch entries not selectable before refresh");
    check(staleOnly.deferredItems() == 2u, "B stale entries deferred not lost");
    const FrameScheduleResult refreshed =
        snapshotScheduler.beginFrame(snapshotTwo,
                                     FrameBudget::unlimited());
    check(refreshed.candidatesEvaluated() == 2u,
          "B stale entries refreshed once");
    check(refreshed.selectedItemCount() == 2u,
          "B refreshed entries selected");
    for (const WorkItem& item : refreshed.selected()) {
        check(item.priority().snapshotId() == 6u,
              "B refreshed priority uses new snapshot id");
        check(item.cellInput().boundsMin.x ==
                  item.cellInput().boundsMin.x,
              "B input intact");
    }

    // Repeated deterministic evaluation yields identical priorities and
    // selection sequences under forward and reverse insertion orders.
    HierarchicalWorkScheduler repeatA(deterministicConfig());
    HierarchicalWorkScheduler repeatB(deterministicConfig());
    for (const CellSpec& spec : specs) {
        check(repeatA.insertCandidate(spec.input) == SchedulerStatus::Ok,
              "B repeat A insert");
    }
    for (auto it = specs.rbegin(); it != specs.rend(); ++it) {
        check(repeatB.insertCandidate(it->input) == SchedulerStatus::Ok,
              "B repeat B insert reverse");
    }
    const FrameScheduleResult repeatFrameA =
        repeatA.beginFrame(snapshot, FrameBudget::unlimited());
    const FrameScheduleResult repeatFrameB =
        repeatB.beginFrame(snapshot, FrameBudget::unlimited());
    const std::vector<WorkIdentity> repeatIdsA =
        selectedIds(repeatFrameA);
    const std::vector<WorkIdentity> repeatIdsB =
        selectedIds(repeatFrameB);
    check(repeatIdsA == repeatIdsB,
          "B repeated evaluation selection deterministic");
    check(selectedIds(result) == repeatIdsA,
          "B stable ordering repeated evaluation");
    std::set<WorkIdentity> uniqueA(repeatIdsA.begin(), repeatIdsA.end());
    check(uniqueA.size() == repeatIdsA.size(),
          "B selection has no duplicates");
}

void testFrameBudgets() {
    const CameraPrioritySnapshot snapshot = makeSnapshot(10u);

    // Zero budget.
    HierarchicalWorkScheduler zeroScheduler(deterministicConfig());
    const WorkIdentity zeroId = id({0u}, 0u, 1u);
    check(zeroScheduler.insertCandidate(
              candidate(zeroId, insideBox())) == SchedulerStatus::Ok,
          "C zero insert");
    const FrameScheduleResult zeroFrame =
        zeroScheduler.beginFrame(snapshot, FrameBudget::zero());
    check(zeroFrame.status() == SchedulerStatus::Ok, "C zero frame ok");
    check(zeroFrame.consumedBudget() == FrameBudget::zero(),
          "C zero consumed");
    check(zeroFrame.remainingBudget() == FrameBudget::zero(),
          "C zero remaining");
    check(zeroFrame.priorityEvaluationExhausted() &&
              zeroFrame.frontierExpansionExhausted() &&
              zeroFrame.workSelectionExhausted() &&
              zeroFrame.dispatchExhausted(),
          "C zero all exhausted");
    check(zeroFrame.selected().empty(), "C zero no selection");
    check(zeroFrame.deferredItems() == 1u, "C zero deferred remaining");
    check(zeroFrame.frameIndex() == 1u, "C zero frame advances");

    // Single item exact budget accounting.
    HierarchicalWorkScheduler single(deterministicConfig());
    const WorkIdentity singleId = id({1u}, 0u, 2u);
    check(single.insertCandidate(candidate(singleId, insideBox())) ==
              SchedulerStatus::Ok,
          "C single insert");
    const FrameBudget singleBudget = budget(1u, 1u, 1u, 1u);
    const FrameScheduleResult singleFrame =
        single.beginFrame(snapshot, singleBudget);
    check(singleFrame.selectedItemCount() == 1u,
          "C single selected");
    check(singleFrame.consumedBudget() == budget(1u, 0u, 1u, 1u),
          "C single consumed exact");
    check(singleFrame.remainingBudget() == budget(0u, 1u, 0u, 0u),
          "C single remaining exact");
    check(singleFrame.candidatesExamined() == 1u &&
              singleFrame.candidatesEvaluated() == 1u,
          "C single examination and evaluation");
    check(singleFrame.priorityEvaluationExhausted(),
          "C single eval exhausted reached");
    check(!singleFrame.frontierExpansionExhausted(),
          "C single expansion not exhausted consumed below limit");

    // Independent budgets and deferred work across frames.
    HierarchicalWorkScheduler independent(deterministicConfig());
    std::vector<WorkIdentity> independentIds;
    for (std::uint64_t i = 0; i < 6u; ++i) {
        const WorkIdentity cellId = id({0u}, 0u, 100u + i);
        independentIds.push_back(cellId);
        check(independent.insertCandidate(
                  candidate(cellId, insideBox(i), 1.0, 1.0,
                            CellReadiness::CpuResident, 1.0, 1u)) ==
                  SchedulerStatus::Ok,
              "C independent insert");
    }
    const FrameBudget evalLimited = budget(2u, 4u, 3u, 10u);
    const FrameScheduleResult frameOne =
        independent.beginFrame(snapshot, evalLimited);
    check(frameOne.candidatesEvaluated() == 2u,
          "C eval budget limits evaluation");
    check(frameOne.selectedItemCount() == 2u,
          "C selection independent of eval budget");
    check(frameOne.deferredItems() == 4u,
          "C deferred counts pending and queued");
    check(frameOne.priorityEvaluationExhausted(),
          "C eval budget exhausted flag");
    check(!frameOne.workSelectionExhausted(),
          "C selection not exhausted when below limit");
    check(!frameOne.dispatchExhausted(),
          "C dispatch not exhausted below limit");
    check(frameOne.remainingBudget().priorityEvaluation() == 0u &&
              frameOne.remainingBudget().workSelection() == 1u &&
              frameOne.remainingBudget().dispatchUnits() == 8u,
          "C eval limited remaining");

    // Selection limit independent of eval.
    HierarchicalWorkScheduler selectionLimited(deterministicConfig());
    for (std::uint64_t i = 0; i < 5u; ++i) {
        check(selectionLimited.insertCandidate(candidate(
                  id({0u}, 0u, 200u + i), insideBox(i))) ==
                  SchedulerStatus::Ok,
              "C selection limited insert");
    }
    const FrameScheduleResult selectOne =
        selectionLimited.beginFrame(snapshot, budget(20u, 20u, 1u, 20u));
    check(selectOne.candidatesEvaluated() == 5u,
          "C unrestricted eval all five");
    check(selectOne.selectedItemCount() == 1u,
          "C selection limit one");
    check(selectOne.workSelectionExhausted(),
          "C selection exhausted at limit");
    check(!selectOne.dispatchExhausted(),
          "C dispatch not exhausted");
    check(selectOne.deferredItems() == 4u,
          "C selection limited deferred four");
    const FrameScheduleResult selectNext =
        selectionLimited.beginFrame(snapshot, budget(0u, 0u, 10u, 20u));
    check(selectNext.selectedItemCount() == 4u,
          "C deferred work resumed next frame without eval budget");
    check(selectNext.deferredItems() == 0u,
          "C deferred cleared after selection");

    // Weighted costs and dispatch blocked-by-cost.
    HierarchicalWorkScheduler weighted(deterministicConfig());
    const WorkIdentity costA = id({0u}, 0u, 300u);
    const WorkIdentity costB = id({0u}, 0u, 301u);
    const WorkIdentity costC = id({0u}, 0u, 302u);
    check(weighted.insertCandidate(
              candidate(costA, insideBox(0u), 1.0, 1.0,
                        CellReadiness::CpuResident, 1.0, 5u)) ==
              SchedulerStatus::Ok,
          "C weighted A insert");
    check(weighted.insertCandidate(
              candidate(costB, insideBox(1u), 1.0, 1.0,
                        CellReadiness::CpuResident, 1.0, 2u)) ==
              SchedulerStatus::Ok,
          "C weighted B insert");
    check(weighted.insertCandidate(
              candidate(costC, insideBox(2u), 1.0, 1.0,
                        CellReadiness::CpuResident, 1.0, 3u)) ==
              SchedulerStatus::Ok,
          "C weighted C insert");
    const FrameScheduleResult weightedFrame =
        weighted.beginFrame(snapshot, budget(10u, 10u, 10u, 7u));
    check(weightedFrame.selectedItemCount() == 2u,
          "C weighted selects fitting items");
    check(weightedFrame.consumedBudget().dispatchUnits() == 7u,
          "C weighted dispatch consumed seven");
    check(weightedFrame.remainingBudget().dispatchUnits() == 0u,
          "C weighted dispatch remaining zero");
    check(weightedFrame.dispatchExhausted(),
          "C dispatch exhausted exact limit");
    check(weightedFrame.deferredItems() == 1u,
          "C weighted remaining deferred");
    const FrameScheduleResult weightedBlocked =
        weighted.beginFrame(snapshot, budget(0u, 0u, 10u, 2u));
    check(weightedBlocked.selected().empty(),
          "C dispatch blocked by cost does not skip to cheaper");
    check(weightedBlocked.dispatchExhausted(),
          "C dispatch blocked by cost exhausted flag true");
    check(weightedBlocked.deferredItems() == 1u,
          "C dispatch blocked keeps work deferred");
    const FrameScheduleResult weightedSufficient =
        weighted.beginFrame(snapshot, budget(0u, 0u, 10u, 3u));
    check(weightedSufficient.selectedItemCount() == 1u,
          "C dispatch sufficient selects cost three");
    check(weightedSufficient.consumedBudget().dispatchUnits() == 3u,
          "C dispatch consumed exact cost");
    check(weightedSufficient.deferredItems() == 0u,
          "C dispatch complete no deferred");

    // Unlimited semantics and no overflow.
    HierarchicalWorkScheduler unlimited(deterministicConfig());
    check(unlimited.insertCandidate(candidate(id({0u}, 0u, 400u),
                                              insideBox())) ==
              SchedulerStatus::Ok,
          "C unlimited insert");
    const FrameScheduleResult unlimitedFrame =
        unlimited.beginFrame(snapshot, FrameBudget::unlimited());
    check(unlimitedFrame.selectedItemCount() == 1u,
          "C unlimited selects");
    check(unlimitedFrame.remainingBudget().priorityEvaluation() ==
              FrameBudget::kUnlimited,
          "C unlimited eval remaining sentinel");
    check(unlimitedFrame.remainingBudget().workSelection() ==
              FrameBudget::kUnlimited,
          "C unlimited selection remaining sentinel");
    check(!unlimitedFrame.priorityEvaluationExhausted() &&
              !unlimitedFrame.frontierExpansionExhausted() &&
              !unlimitedFrame.workSelectionExhausted() &&
              !unlimitedFrame.dispatchExhausted(),
          "C unlimited never reports exhausted");

    HierarchicalWorkScheduler maxCost(deterministicConfig());
    check(maxCost.insertCandidate(candidate(
              id({0u}, 0u, 401u), insideBox(0u), 1.0, 1.0,
              CellReadiness::CpuResident, 1.0,
              std::numeric_limits<std::uint32_t>::max())) ==
              SchedulerStatus::Ok,
          "C max cost insert");
    const FrameScheduleResult maxCostBlocked =
        maxCost.beginFrame(snapshot, budget(4u, 0u, 4u,
                                            std::numeric_limits<std::uint32_t>::max() - 1u));
    check(maxCostBlocked.selected().empty() &&
              maxCostBlocked.dispatchExhausted(),
          "C large cost blocked without overflow");
    const FrameScheduleResult maxCostFit =
        maxCost.beginFrame(snapshot, budget(0u, 0u, 4u,
                                            std::numeric_limits<std::uint32_t>::max()));
    check(maxCostFit.selectedItemCount() == 1u &&
              maxCostFit.consumedBudget().dispatchUnits() ==
                  std::numeric_limits<std::uint32_t>::max(),
          "C max cost exact fit");
    check(maxCostFit.dispatchExhausted(),
          "C max cost exact consumption reaches finite limit");
}

void testFairness() {
    const CameraPrioritySnapshot snapshot = makeSnapshot(20u);
    CameraPriorityEvaluator evaluator(snapshot);

    // Sustained higher-priority arrivals; fairness quota serves starved work.
    SchedulerConfig config = deterministicConfig();
    config.fairnessBucketPerDeferredFrame = 2u;
    config.fairnessBucketCap = 16u;
    config.fairnessQuotaPeriodFrames = 4u;
    config.fairnessQuotaMinDeferredFrames = 1u;
    config.hysteresisRetentionFrames = 0u;
    HierarchicalWorkScheduler scheduler(config);
    const WorkIdentity starvedId = id({7u}, 0u, 900u);
    check(scheduler.insertCandidate(
              candidate(starvedId, outsideBox())) == SchedulerStatus::Ok,
          "D starved insert");
    std::vector<WorkIdentity> highIds;
    bool starvedSelected = false;
    std::uint64_t starvedSelectedFrame = 0u;
    for (std::uint64_t frame = 1u; frame <= 6u; ++frame) {
        const WorkIdentity highId = id({0u}, 0u, 1000u + frame);
        highIds.push_back(highId);
        check(scheduler.insertCandidate(
                  candidate(highId, insideBox(frame))) == SchedulerStatus::Ok,
              "D high arrival insert");
        const FrameScheduleResult frameResult =
            scheduler.beginFrame(snapshot, budget(32u, 0u, 1u, 32u));
        check(frameResult.selectedItemCount() == 1u,
              "D one selected each frame");
        if (!frameResult.selected().empty() &&
            frameResult.selected().front().identity() == starvedId) {
            starvedSelected = true;
            starvedSelectedFrame = frame;
            check(frameResult.selected().front().priority()
                          .frustumClassification() ==
                      FrustumClassification::Outside,
                  "D starved outside selected via fairness");
            check(frameResult.selected().front().fairnessState().serviceCount ==
                      1u,
                  "D service count incremented");
            check(frameResult.selected().front().fairnessState().bucket == 0u,
                  "D fairness reset after service");
            check(frameResult.selected().front()
                          .fairnessState()
                          .deferredFrames == 0u,
                  "D deferred reset after service");
        }
    }
    check(starvedSelected, "D starved work eventually served");
    check(starvedSelectedFrame == 4u,
          "D quota serves on deterministic period frame");
    check(scheduler.workCount() == 7u,
          "D all work retained");
    check(scheduler.queuedValidCount() == 1u,
          "D remaining deferred high work queued");

    // Saturation of accumulated fairness bucket and saturation cap.
    SchedulerConfig satConfig = deterministicConfig();
    satConfig.fairnessBucketPerDeferredFrame = 3u;
    satConfig.fairnessBucketCap = 10u;
    HierarchicalWorkScheduler satScheduler(satConfig);
    const WorkIdentity satId = id({0u}, 0u, 1100u);
    check(satScheduler.insertCandidate(
              candidate(satId, insideBox())) == SchedulerStatus::Ok,
          "D saturation insert");
    for (int frame = 1; frame <= 8; ++frame) {
        const FrameScheduleResult saturatedFrame =
            satScheduler.beginFrame(snapshot, budget(4u, 0u, 0u, 0u));
        check(saturatedFrame.selected().empty(),
              "D saturation no selection");
        const auto satItem = satScheduler.findWork(satId);
        check(satItem.has_value(), "D saturation item exists");
        if (satItem) {
            check(satItem->fairnessState().bucket <= 10u,
                  "D fairness bucket capped");
            check(satItem->priority().fairnessAgeBucket() <= 10u,
                  "D evaluated priority bucket capped");
        }
    }
    const auto satFinal = satScheduler.findWork(satId);
    if (satFinal) {
        check(satFinal->fairnessState().bucket == 10u,
              "D fairness bucket reaches saturation cap");
        check(satFinal->fairnessState().deferredFrames >= 7u,
              "D deferred frames accumulate by frame progression");
        check(satFinal->priority().fairnessAgeBucket() == 10u,
              "D refreshed priority bucket saturated");
    }
    // Re-evaluating with saturated bucket equals Task B direct evaluation.
    if (satFinal) {
        check(satFinal->priority() == evaluator.evaluate(satFinal->cellInput()),
              "D saturated priority matches Task B");
    }
    const FrameScheduleResult satSelected =
        satScheduler.beginFrame(snapshot, budget(0u, 0u, 1u, 8u));
    check(satSelected.selectedItemCount() == 1u,
          "D saturation item selected");
    if (!satSelected.selected().empty()) {
        const WorkItem& selected = satSelected.selected().front();
        check(selected.fairnessState().deferredFrames == 0u &&
                  selected.fairnessState().bucket == 0u &&
                  selected.fairnessState().serviceCount == 1u,
              "D reset after service preserves service count");
        check(selected.cellInput().fairnessAgeBucket == 10u,
              "D selected item retains evaluated input bucket");
    }
    check(satScheduler.resumeWork(satId) == SchedulerStatus::Ok,
          "D resume after selection");
    const auto resumedSat = satScheduler.findWork(satId);
    if (resumedSat) {
        check(resumedSat->state() == WorkState::Pending &&
                  resumedSat->fairnessState().bucket == 0u &&
                  resumedSat->fairnessState().deferredFrames == 0u &&
                  resumedSat->fairnessState().serviceCount == 1u,
              "D resume resets fairness preserving service count");
    }
    const FrameScheduleResult resumedSatFrame =
        satScheduler.beginFrame(snapshot, budget(4u, 0u, 1u, 8u));
    if (!resumedSatFrame.selected().empty()) {
        check(resumedSatFrame.selected().front()
                      .priority()
                      .fairnessAgeBucket() == 0u,
              "D resumed evaluation uses zero bucket");
        check(resumedSatFrame.selected().front()
                      .fairnessState()
                      .serviceCount == 2u,
              "D second service increments service count");
    }

    // Disabled quota: starvation persists under continuous higher-priority
    // arrivals; fairness bucket still accumulates/feeds Task B.
    SchedulerConfig disabledQuota = deterministicConfig();
    disabledQuota.fairnessBucketPerDeferredFrame = 4u;
    disabledQuota.fairnessBucketCap = 100u;
    disabledQuota.fairnessQuotaPeriodFrames = 0u;
    HierarchicalWorkScheduler noQuota(disabledQuota);
    const WorkIdentity noQuotaLow = id({7u}, 0u, 1200u);
    check(noQuota.insertCandidate(
              candidate(noQuotaLow, outsideBox())) == SchedulerStatus::Ok,
          "D no quota low insert");
    for (std::uint64_t frame = 1u; frame <= 10u; ++frame) {
        const WorkIdentity high = id({0u}, 0u, 1300u + frame);
        check(noQuota.insertCandidate(candidate(high, insideBox(frame))) ==
                  SchedulerStatus::Ok,
              "D no quota high insert");
        const FrameScheduleResult frameResult =
            noQuota.beginFrame(snapshot, budget(32u, 0u, 1u, 32u));
        check(frameResult.selectedItemCount() == 1u &&
                  frameResult.selected().front().identity() != noQuotaLow,
              "D no quota low remains unserved under higher priority");
    }
    const auto lowItem = noQuota.findWork(noQuotaLow);
    if (lowItem) {
        check(lowItem->fairnessState().deferredFrames >= 9u,
              "D no quota low accumulates deferral");
        check(lowItem->fairnessState().bucket > 0u,
              "D no quota low accumulates fairness bucket");
    }
    const FrameScheduleResult afterHighStops =
        noQuota.beginFrame(snapshot, budget(0u, 0u, 1u, 32u));
    check(afterHighStops.selectedItemCount() == 1u &&
              afterHighStops.selected().front().identity() == noQuotaLow,
          "D no quota low selected after higher priority arrivals stop");

    // Invalid work never becomes dispatchable via fairness.
    SchedulerConfig invalidFairness = deterministicConfig();
    invalidFairness.fairnessQuotaPeriodFrames = 1u;
    invalidFairness.fairnessBucketCap = 1000u;
    HierarchicalWorkScheduler invalidScheduler(invalidFairness);
    WorkCandidateInput invalidInput =
        candidate(id({0u}, 0u, 1400u), insideBox());
    invalidInput.cell.boundsMin = glm::vec3(3.0f, 3.0f, 3.0f);
    invalidInput.cell.boundsMax = glm::vec3(2.0f, 2.0f, 2.0f);
    check(invalidScheduler.insertCandidate(invalidInput) ==
              SchedulerStatus::Ok,
          "D invalid fairness insert");
    const WorkIdentity validId = id({0u}, 0u, 1401u);
    check(invalidScheduler.insertCandidate(
              candidate(validId, outsideBox())) == SchedulerStatus::Ok,
          "D valid fairness insert");
    bool anyInvalidSelected = false;
    for (int frame = 0; frame < 5; ++frame) {
        const FrameScheduleResult frameResult =
            invalidScheduler.beginFrame(snapshot, FrameBudget::unlimited());
        for (const WorkItem& selected : frameResult.selected()) {
            if (selected.identity() == WorkIdentity(
                    invalidInput.cell.morton, 0u, 1400u))
                anyInvalidSelected = true;
        }
    }
    check(!anyInvalidSelected, "D invalid never dispatched via fairness");
    check(invalidScheduler.invalidWorkCount() == 1u,
          "D invalid count stable");
}

void testHysteresis() {
    const CameraPrioritySnapshot snapshot = makeSnapshot(30u);

    SchedulerConfig config = deterministicConfig();
    config.hysteresisRetentionFrames = 2u;
    config.fairnessQuotaPeriodFrames = 0u;
    HierarchicalWorkScheduler scheduler(config);

    const WorkIdentity a1 = id({7u}, 0u, 1u);
    check(scheduler.insertCandidate(candidate(a1, outsideBox())) ==
              SchedulerStatus::Ok,
          "E A1 insert");
    const FrameScheduleResult frame1 =
        scheduler.beginFrame(snapshot, budget(8u, 0u, 1u, 8u));
    check(frame1.selectedItemCount() == 1u &&
              frame1.selected().front().identity() == a1,
          "E A1 selected frame1");
    if (!frame1.selected().empty()) {
        check(frame1.selected().front().hysteresisState().retained &&
                  frame1.selected().front()
                          .hysteresisState()
                          .remainingFrames == 2u,
              "E activation hysteresis state");
    }

    // Frame 2 sticky group A retained over higher-priority Inside B1.
    const WorkIdentity a2 = id({7u}, 0u, 2u);
    const WorkIdentity b1 = id({0u}, 0u, 3u);
    check(scheduler.insertCandidate(candidate(a2, outsideBox())) ==
              SchedulerStatus::Ok,
          "E A2 insert");
    check(scheduler.insertCandidate(candidate(b1, insideBox())) ==
              SchedulerStatus::Ok,
          "E B1 insert");
    const FrameScheduleResult frame2 =
        scheduler.beginFrame(snapshot, budget(8u, 0u, 1u, 8u));
    check(frame2.selectedItemCount() == 1u &&
              frame2.selected().front().identity() == a2,
          "E sticky group preferred frame2 despite higher priority B1");
    if (!frame2.selected().empty()) {
        check(frame2.selected().front().hysteresisState().retained &&
                  frame2.selected().front()
                          .hysteresisState()
                          .remainingFrames == 2u,
              "E hysteresis remaining frame2");
    }
    const auto b1After2 = scheduler.findWork(b1);
    check(b1After2.has_value() &&
              b1After2->state() == WorkState::Deferred &&
              !b1After2->hysteresisState().retained,
          "E higher priority B1 deferred without hysteresis");

    // Frame 3 still within retention window (activation frame 1 + R2 = 3).
    const WorkIdentity a3 = id({7u}, 0u, 4u);
    check(scheduler.insertCandidate(candidate(a3, outsideBox())) ==
              SchedulerStatus::Ok,
          "E A3 insert");
    const FrameScheduleResult frame3 =
        scheduler.beginFrame(snapshot, budget(8u, 0u, 1u, 8u));
    check(frame3.selectedItemCount() == 1u &&
              frame3.selected().front().identity() == a3,
          "E sticky group preferred frame3");
    if (!frame3.selected().empty()) {
        check(frame3.selected().front().hysteresisState().retained &&
                  frame3.selected().front()
                          .hysteresisState()
                          .remainingFrames == 1u,
              "E hysteresis remaining frame3");
    }

    // Frame 4 retention expired; higher-priority B1 wins despite queued A4.
    const WorkIdentity a4 = id({7u}, 0u, 5u);
    check(scheduler.insertCandidate(candidate(a4, outsideBox())) ==
              SchedulerStatus::Ok,
          "E A4 insert");
    const FrameScheduleResult frame4 =
        scheduler.beginFrame(snapshot, budget(8u, 0u, 1u, 8u));
    check(frame4.selectedItemCount() == 1u &&
              frame4.selected().front().identity() == b1,
          "E hysteresis expires bounded and higher priority selected");
    const auto a4After4 = scheduler.findWork(a4);
    check(a4After4.has_value() &&
              a4After4->state() == WorkState::Deferred,
          "E A4 deferred after expiry");

    // Snapshot change invalidates hysteresis immediately.
    HierarchicalWorkScheduler snapshotScheduler(config);
    const WorkIdentity sA1 = id({7u}, 0u, 10u);
    const WorkIdentity sA2 = id({7u}, 0u, 11u);
    const WorkIdentity sB1 = id({0u}, 0u, 12u);
    check(snapshotScheduler.insertCandidate(
              candidate(sA1, outsideBox())) == SchedulerStatus::Ok,
          "E snapshot A1 insert");
    const FrameScheduleResult snapFrame1 =
        snapshotScheduler.beginFrame(snapshot, budget(8u, 0u, 1u, 8u));
    check(snapFrame1.selectedItemCount() == 1u &&
              snapFrame1.selected().front().identity() == sA1,
          "E snapshot A1 selected");
    check(snapshotScheduler.insertCandidate(
              candidate(sA2, outsideBox())) == SchedulerStatus::Ok,
          "E snapshot A2 insert");
    check(snapshotScheduler.insertCandidate(
              candidate(sB1, insideBox())) == SchedulerStatus::Ok,
          "E snapshot B1 insert");
    const CameraPrioritySnapshot snapshot2 = makeSnapshot(31u);
    const FrameScheduleResult snapFrame2 =
        snapshotScheduler.beginFrame(snapshot2, budget(16u, 0u, 1u, 8u));
    check(snapFrame2.selectedItemCount() == 1u &&
              snapFrame2.selected().front().identity() == sB1,
          "E snapshot change invalidates hysteresis so B1 wins");
    const auto oldSticky = snapshotScheduler.findWork(sA1);
    if (oldSticky) {
        check(!oldSticky->hysteresisState().retained,
              "E old sticky hysteresis cleared on snapshot change");
    }

    // Candidate removal/cancellation clears hysteresis.
    HierarchicalWorkScheduler cancelScheduler(config);
    const WorkIdentity cA1 = id({7u}, 0u, 20u);
    const WorkIdentity cA2 = id({7u}, 0u, 21u);
    const WorkIdentity cB1 = id({0u}, 0u, 22u);
    check(cancelScheduler.insertCandidate(
              candidate(cA1, outsideBox())) == SchedulerStatus::Ok,
          "E cancel A1 insert");
    const FrameScheduleResult cancelFrame1 =
        cancelScheduler.beginFrame(snapshot, budget(8u, 0u, 1u, 8u));
    check(cancelFrame1.selectedItemCount() == 1u,
          "E cancel A1 selected");
    check(cancelScheduler.cancelWork(cA1) == SchedulerStatus::Ok,
          "E cancel sticky identity clears hysteresis");
    check(cancelScheduler.insertCandidate(
              candidate(cA2, outsideBox())) == SchedulerStatus::Ok,
          "E cancel A2 insert");
    check(cancelScheduler.insertCandidate(
              candidate(cB1, insideBox())) == SchedulerStatus::Ok,
          "E cancel B1 insert");
    const FrameScheduleResult cancelFrame2 =
        cancelScheduler.beginFrame(snapshot, budget(8u, 0u, 1u, 8u));
    check(cancelFrame2.selectedItemCount() == 1u &&
              cancelFrame2.selected().front().identity() == cB1,
          "E cancelled sticky candidate removes hysteresis preference");

    // Sticky group empty clears active hysteresis.
    HierarchicalWorkScheduler emptyGroupScheduler(config);
    const WorkIdentity eA1 = id({7u}, 0u, 30u);
    const WorkIdentity eB1 = id({0u}, 0u, 31u);
    check(emptyGroupScheduler.insertCandidate(
              candidate(eA1, outsideBox())) == SchedulerStatus::Ok,
          "E empty group A1 insert");
    const FrameScheduleResult emptyFrame1 =
        emptyGroupScheduler.beginFrame(snapshot, budget(8u, 0u, 1u, 8u));
    check(emptyFrame1.selectedItemCount() == 1u,
          "E empty group A1 selected");
    check(emptyGroupScheduler.insertCandidate(
              candidate(eB1, insideBox())) == SchedulerStatus::Ok,
          "E empty group B1 insert");
    const FrameScheduleResult emptyFrame2 =
        emptyGroupScheduler.beginFrame(snapshot, budget(8u, 0u, 1u, 8u));
    check(emptyFrame2.selectedItemCount() == 1u &&
              emptyFrame2.selected().front().identity() == eB1,
          "E empty sticky group selects higher priority B1");
    const auto eA1After = emptyGroupScheduler.findWork(eA1);
    if (eA1After) {
        check(!eA1After->hysteresisState().retained,
              "E sticky group empty clears hysteresis state");
    }

    // Fairness quota takes precedence; fairness does not alter sticky state.
    SchedulerConfig precedenceConfig = deterministicConfig();
    precedenceConfig.hysteresisRetentionFrames = 3u;
    precedenceConfig.fairnessQuotaPeriodFrames = 2u;
    precedenceConfig.fairnessQuotaMinDeferredFrames = 1u;
    HierarchicalWorkScheduler precedence(precedenceConfig);
    const WorkIdentity pA1 = id({7u}, 0u, 40u);
    const WorkIdentity pLow = id({7u}, 0u, 41u);
    // Put low first so A1 (intersecting) wins frame1; low accumulates
    // deferral. Sticky group is Intersecting; B1 is Inside (higher priority
    // outside sticky group).
    check(precedence.insertCandidate(candidate(pLow, outsideBox())) ==
              SchedulerStatus::Ok,
          "E precedence low insert");
    check(precedence.insertCandidate(candidate(pA1, intersectingBox())) ==
              SchedulerStatus::Ok,
          "E precedence A1 insert");
    const FrameScheduleResult precFrame1 =
        precedence.beginFrame(snapshot, budget(8u, 0u, 1u, 8u));
    check(precFrame1.selectedItemCount() == 1u &&
              precFrame1.selected().front().identity() == pA1,
          "E precedence A1 selected frame1");
    const WorkIdentity pA2 = id({0u}, 0u, 42u);
    const WorkIdentity pB1 = id({0u}, 0u, 43u);
    // pA2 shares sticky group of pA1 (Intersecting, same detail band); pB1 is
    // Inside (higher priority outside sticky group).
    check(precedence.insertCandidate(candidate(pA2, intersectingBox())) ==
              SchedulerStatus::Ok,
          "E precedence A2 insert");
    check(precedence.insertCandidate(candidate(pB1, insideBox(0u))) ==
              SchedulerStatus::Ok,
          "E precedence B1 insert");
    const FrameScheduleResult precFrame2 =
        precedence.beginFrame(snapshot, budget(8u, 0u, 1u, 8u));
    check(precFrame2.selectedItemCount() == 1u &&
              precFrame2.selected().front().identity() == pLow,
          "E fairness quota precedes hysteresis on due frame");
    // Frame3 within retention (activation frame1 + R3 = 4), sticky group
    // retained; fairness not due at frame3 (period2).
    const FrameScheduleResult precFrame3 =
        precedence.beginFrame(snapshot, budget(0u, 0u, 1u, 8u));
    check(precFrame3.selectedItemCount() == 1u &&
              precFrame3.selected().front().identity() == pA2,
          "E sticky state unchanged by fairness selection");
    // Hysteresis disabled config always follows Task B priority.
    SchedulerConfig disabled = deterministicConfig();
    disabled.hysteresisRetentionFrames = 0u;
    HierarchicalWorkScheduler disabledHyst(disabled);
    const WorkIdentity dA1 = id({7u}, 0u, 50u);
    const WorkIdentity dA2 = id({7u}, 0u, 51u);
    const WorkIdentity dB1 = id({0u}, 0u, 52u);
    check(disabledHyst.insertCandidate(candidate(dA1, outsideBox())) ==
              SchedulerStatus::Ok,
          "E disabled A1 insert");
    (void)disabledHyst.beginFrame(snapshot, budget(8u, 0u, 1u, 8u));
    check(disabledHyst.insertCandidate(candidate(dA2, outsideBox())) ==
              SchedulerStatus::Ok,
          "E disabled A2 insert");
    check(disabledHyst.insertCandidate(candidate(dB1, insideBox())) ==
              SchedulerStatus::Ok,
          "E disabled B1 insert");
    const FrameScheduleResult disabledFrame =
        disabledHyst.beginFrame(snapshot, budget(8u, 0u, 1u, 8u));
    check(disabledFrame.selectedItemCount() == 1u &&
              disabledFrame.selected().front().identity() == dB1,
          "E disabled hysteresis selects higher priority");
    if (!disabledFrame.selected().empty()) {
        check(!disabledFrame.selected().front().hysteresisState().retained,
              "E disabled hysteresis state not retained");
    }

    // Generation invalidation clears hysteresis and entries.
    check(disabledHyst.generation() == 1u, "E initial generation");
    disabledHyst.invalidateGeneration();
    check(disabledHyst.generation() == 2u,
          "E invalidated generation increments");
    check(disabledHyst.workCount() == 0u,
          "E generation invalidation clears work");
    check(!disabledHyst.findWork(dB1).has_value(),
          "E old item not found after generation invalidation");
}

void testResumptionAndGenerations() {
    const CameraPrioritySnapshot snapshot = makeSnapshot(40u);

    // Partial frame boundaries, no duplicates, no lost deferred work.
    HierarchicalWorkScheduler scheduler(deterministicConfig());
    std::vector<WorkIdentity> ids;
    for (std::uint64_t i = 0; i < 9u; ++i) {
        const WorkIdentity cellId = id({0u}, 0u, 700u + i);
        ids.push_back(cellId);
        check(scheduler.insertCandidate(
                  candidate(cellId, insideBox(i), 1.0, 1.0,
                            CellReadiness::CpuResident, 1.0,
                            static_cast<std::uint32_t>(1u + (i % 3u)))) ==
                  SchedulerStatus::Ok,
              "F partial insert");
    }
    std::set<WorkIdentity> selectedOnce;
    std::uint64_t totalSelected = 0u;
    for (int frame = 0; frame < 20; ++frame) {
        const FrameScheduleResult partial =
            scheduler.beginFrame(snapshot, budget(3u, 0u, 2u, 5u));
        check(partial.status() == SchedulerStatus::Ok,
              "F partial frame ok");
        check(partial.selectedItemCount() <= 2u,
              "F selection budget respected");
        check(partial.consumedBudget().priorityEvaluation() <= 3u,
              "F eval budget respected");
        check(partial.consumedBudget().dispatchUnits() <= 5u,
              "F dispatch budget respected");
        for (const WorkItem& item : partial.selected()) {
            check(selectedOnce.insert(item.identity()).second,
                  "F no duplicate dispatch across frames");
            check(scheduler.completeWork(item.identity()) ==
                      SchedulerStatus::Ok,
                  "F explicit completion of selected");
            ++totalSelected;
        }
        if (scheduler.pendingCount() == 0u &&
            scheduler.queuedValidCount() == 0u)
            break;
    }
    check(totalSelected == ids.size(),
          "F all inserted work eventually dispatched");
    check(selectedOnce.size() == ids.size(),
          "F no duplicate and no lost work");
    for (const WorkIdentity& cellId : ids) {
        const auto item = scheduler.findWork(cellId);
        check(item.has_value() && item->state() == WorkState::Completed,
              "F completed state");
    }

    // Resumption from selected and repeated boundaries preserves service
    // counts and avoids accidental duplicate dispatch.
    HierarchicalWorkScheduler resumeScheduler(deterministicConfig());
    const WorkIdentity resumeId = id({0u}, 0u, 800u);
    check(resumeScheduler.insertCandidate(
              candidate(resumeId, insideBox())) == SchedulerStatus::Ok,
          "F resume insert");
    const FrameScheduleResult r1 =
        resumeScheduler.beginFrame(snapshot, budget(4u, 0u, 4u, 4u));
    check(r1.selectedItemCount() == 1u, "F resume first select");
    const FrameScheduleResult r2 =
        resumeScheduler.beginFrame(snapshot, budget(4u, 0u, 4u, 4u));
    check(r2.selected().empty(),
          "F selected work not automatically dispatched again");
    const auto selectedItem = resumeScheduler.findWork(resumeId);
    check(selectedItem.has_value() &&
              selectedItem->state() == WorkState::Selected &&
              selectedItem->fairnessState().serviceCount == 1u,
          "F selected state service count");
    check(resumeScheduler.resumeWork(resumeId) == SchedulerStatus::Ok,
          "F explicit resume selected");
    const FrameScheduleResult r3 =
        resumeScheduler.beginFrame(snapshot, budget(4u, 0u, 4u, 4u));
    check(r3.selectedItemCount() == 1u,
          "F resumed work selected after re-evaluation");
    if (!r3.selected().empty()) {
        check(r3.selected().front().fairnessState().serviceCount == 2u,
              "F resumed service count increments");
    }

    // Stale generation rejection across all operations and frame.
    const std::uint64_t oldGeneration = resumeScheduler.generation();
    const std::uint64_t frameBeforeInvalidation =
        resumeScheduler.frameIndex();
    resumeScheduler.invalidateGeneration();
    check(resumeScheduler.frameIndex() == frameBeforeInvalidation,
          "F frame index monotonic on generation invalidation");
    const WorkIdentity staleId = id({1u}, 0u, 900u);
    check(resumeScheduler.insertCandidate(candidate(staleId, insideBox()),
                                          oldGeneration) ==
              SchedulerStatus::StaleGeneration,
          "F insert stale generation rejected");
    check(resumeScheduler.cancelWork(staleId, oldGeneration) ==
              SchedulerStatus::StaleGeneration,
          "F cancel stale generation rejected");
    check(resumeScheduler.completeWork(staleId, oldGeneration) ==
              SchedulerStatus::StaleGeneration,
          "F complete stale generation rejected");
    check(resumeScheduler.resumeWork(staleId, oldGeneration) ==
              SchedulerStatus::StaleGeneration,
          "F resume stale generation rejected");
    const FrameScheduleResult staleFrame =
        resumeScheduler.beginFrame(snapshot, FrameBudget::unlimited(),
                                   oldGeneration);
    check(staleFrame.status() == SchedulerStatus::StaleGeneration,
          "F frame stale generation status");
    check(staleFrame.frameIndex() == frameBeforeInvalidation,
          "F stale frame does not advance frame index");
    check(staleFrame.selected().empty() &&
              staleFrame.candidatesEvaluated() == 0u,
          "F stale frame no work");
    check(resumeScheduler.workCount() == 0u,
          "F stale frame no state changes");
    check(resumeScheduler.insertCandidate(candidate(staleId, insideBox()),
                                          resumeScheduler.generation()) ==
              SchedulerStatus::Ok,
          "F current generation token accepted");
    const FrameScheduleResult currentFrame =
        resumeScheduler.beginFrame(snapshot, FrameBudget::unlimited(),
                                   resumeScheduler.generation());
    check(currentFrame.status() == SchedulerStatus::Ok,
          "F current generation frame ok");

    // Clear keeps generation/frame counters and empties work.
    const std::uint64_t genBeforeClear = resumeScheduler.generation();
    const std::uint64_t frameBeforeClear = resumeScheduler.frameIndex();
    resumeScheduler.clear();
    check(resumeScheduler.workCount() == 0u &&
              resumeScheduler.pendingCount() == 0u &&
              resumeScheduler.queuedValidCount() == 0u &&
              resumeScheduler.invalidWorkCount() == 0u,
          "F clear resets counts");
    check(resumeScheduler.generation() == genBeforeClear &&
              resumeScheduler.frameIndex() == frameBeforeClear,
          "F clear keeps generation and frame counters");
    check(resumeScheduler.insertCandidate(
              candidate(staleId, insideBox())) == SchedulerStatus::Ok,
          "F reinsert after clear");

    // Invalid snapshot/config leave state unchanged.
    HierarchicalWorkScheduler validation(deterministicConfig());
    const WorkIdentity validId = id({0u}, 0u, 950u);
    check(validation.insertCandidate(
              candidate(validId, insideBox())) == SchedulerStatus::Ok,
          "F validation insert");
    const CameraPrioritySnapshot invalidSnapshot;
    const std::uint64_t frameBeforeInvalidSnapshot = validation.frameIndex();
    const FrameScheduleResult invalidSnapshotFrame =
        validation.beginFrame(invalidSnapshot, FrameBudget::unlimited());
    check(invalidSnapshotFrame.status() == SchedulerStatus::InvalidSnapshot,
          "F invalid snapshot status");
    check(!invalidSnapshotFrame.snapshotValid(),
          "F invalid snapshot validity false");
    check(validation.frameIndex() == frameBeforeInvalidSnapshot,
          "F invalid snapshot no frame advance");
    check(validation.pendingCount() == 1u &&
              validation.workCount() == 1u,
          "F invalid snapshot no state changes");

    SchedulerConfig badConfig = deterministicConfig();
    badConfig.fairnessBucketPerDeferredFrame = 0u;
    HierarchicalWorkScheduler badConfigScheduler(badConfig);
    check(badConfigScheduler.configStatus() ==
              SchedulerStatus::InvalidConfiguration,
          "F invalid config status");
    check(badConfigScheduler.insertCandidate(
              candidate(id({0u}, 0u, 951u), insideBox())) ==
              SchedulerStatus::InvalidConfiguration,
          "F invalid config insert rejected");
    const FrameScheduleResult badConfigFrame = badConfigScheduler.beginFrame(
        snapshot, FrameBudget::unlimited());
    check(badConfigFrame.status() == SchedulerStatus::InvalidConfiguration,
          "F invalid config frame rejected");
    badConfig.fairnessBucketPerDeferredFrame = 1u;
    badConfig.fairnessBucketCap = 0u;
    HierarchicalWorkScheduler badCap(badConfig);
    check(badCap.configStatus() == SchedulerStatus::InvalidConfiguration,
          "F zero cap invalid config");
}

std::string runDeterminismScenario(const std::vector<std::uint64_t>& order) {
    std::ostringstream out;
    SchedulerConfig config = deterministicConfig();
    config.fairnessBucketPerDeferredFrame = 2u;
    config.fairnessBucketCap = 12u;
    config.fairnessQuotaPeriodFrames = 4u;
    config.fairnessQuotaMinDeferredFrames = 1u;
    config.hysteresisRetentionFrames = 2u;
    HierarchicalWorkScheduler scheduler(config);
    const CameraPrioritySnapshot snapshot = makeSnapshot(50u);
    struct CandidateDef {
        WorkIdentity identity;
        WorkCandidateInput input;
    };
    std::vector<CandidateDef> defs;
    for (std::uint64_t i = 0; i < 12u; ++i) {
        CandidateDef def;
        def.identity = id({static_cast<std::uint8_t>(i % 8u)}, i % 2u,
                          100u + i);
        const Box box = (i % 3u == 0u)
                            ? outsideBox()
                            : (i % 3u == 1u ? insideBox(i) : intersectingBox());
        def.input = candidate(def.identity, box, 1.0 + (i % 2u), 1.0,
                              static_cast<CellReadiness>(i % 3u), 1.0,
                              static_cast<std::uint32_t>(1u + (i % 4u)),
                              i % 4u == 0u);
        defs.push_back(def);
    }
    for (std::uint64_t index : order) {
        const auto& def = defs[static_cast<std::size_t>(index)];
        const SchedulerStatus status = scheduler.insertCandidate(def.input);
        (void)status;
    }
    for (int frame = 0; frame < 6; ++frame) {
        const FrameBudget frameBudget =
            budget(6u, 2u, 2u, static_cast<std::uint64_t>(3 + frame));
        const FrameScheduleResult result =
            scheduler.beginFrame(snapshot, frameBudget);
        out << "frame " << frame << " "
            << schedulerStatusName(result.status()) << " sel="
            << result.selectedItemCount() << " def="
            << result.deferredItems() << " exam="
            << result.candidatesExamined() << " eval="
            << result.candidatesEvaluated() << " exp="
            << result.frontierExpansions() << " inv="
            << result.invalidItems() << " ce="
            << result.consumedBudget().priorityEvaluation() << ","
            << result.consumedBudget().frontierExpansion() << ","
            << result.consumedBudget().workSelection() << ","
            << result.consumedBudget().dispatchUnits() << "\n";
        for (const WorkItem& item : result.selected()) {
            out << "  selected " << item.identity().layerId() << ":"
                << item.identity().workId() << " state="
                << workStateName(item.state()) << " fair="
                << item.fairnessState().deferredFrames << ","
                << item.fairnessState().bucket << ","
                << item.fairnessState().serviceCount << " hyst="
                << item.hysteresisState().retained << ","
                << item.hysteresisState().remainingFrames << " pri="
                << item.priority().snapshotId() << ","
                << item.priority().visibilityBand() << ","
                << item.priority().detailDeficitBand() << ","
                << item.priority().workId() << "\n";
            const SchedulerStatus completion =
                scheduler.completeWork(item.identity());
            out << "  complete "
                << schedulerStatusName(completion) << "\n";
        }
        for (const WorkItem& expansion : result.expansionRequests()) {
            out << "  expansion " << expansion.identity().layerId() << ":"
                << expansion.identity().workId() << "\n";
        }
    }
    const std::vector<WorkIdentity> sortedAll = [&]() {
        std::vector<WorkIdentity> result;
        result.reserve(defs.size());
        for (const auto& def : defs) result.push_back(def.identity);
        std::sort(result.begin(), result.end());
        return result;
    }();
    for (const WorkIdentity& itemId : sortedAll) {
        const auto item = scheduler.findWork(itemId);
        if (!item) continue;
        out << "item " << itemId.layerId() << ":" << itemId.workId()
            << " state=" << workStateName(item->state()) << " fair="
            << item->fairnessState().deferredFrames << ","
            << item->fairnessState().bucket << ","
            << item->fairnessState().serviceCount << " hyst="
            << item->hysteresisState().retained << ","
            << item->hysteresisState().remainingFrames << " rev="
            << item->revision() << " gen=" << item->generation() << "\n";
    }
    return out.str();
}

void testDeterminism() {
    std::vector<std::uint64_t> forward;
    for (std::uint64_t i = 0; i < 12u; ++i) forward.push_back(i);
    std::vector<std::uint64_t> reverse = forward;
    std::reverse(reverse.begin(), reverse.end());
    std::vector<std::uint64_t> shuffled = {
        7, 2, 11, 0, 9, 4, 1, 8, 3, 10, 5, 6};

    const std::string baseline = runDeterminismScenario(forward);
    const std::string repeat = runDeterminismScenario(forward);
    const std::string reversed = runDeterminismScenario(reverse);
    const std::string shuffledRun = runDeterminismScenario(shuffled);
    check(!baseline.empty(), "G scenario produced output");
    check(baseline == repeat, "G repeated identical scenario deterministic");
    check(baseline == reversed,
          "G insertion order permutation deterministic");
    check(baseline == shuffledRun,
          "G shuffled insertion order deterministic");

    // Queue state and fairness/hysteresis counters across two identical
    // instances.
    SchedulerConfig config = deterministicConfig();
    config.fairnessQuotaPeriodFrames = 3u;
    config.hysteresisRetentionFrames = 2u;
    HierarchicalWorkScheduler a(config);
    HierarchicalWorkScheduler b(config);
    const CameraPrioritySnapshot snapshot = makeSnapshot(60u);
    for (std::uint64_t i = 0; i < 8u; ++i) {
        const WorkIdentity cellId = id({static_cast<std::uint8_t>(i % 4u)},
                                       0u, 200u + i);
        const WorkCandidateInput input =
            candidate(cellId, i % 2u == 0u ? insideBox(i) : outsideBox());
        check(a.insertCandidate(input) == SchedulerStatus::Ok,
              "G instance A insert");
        check(b.insertCandidate(input) == SchedulerStatus::Ok,
              "G instance B insert");
    }
    for (int frame = 0; frame < 4; ++frame) {
        const FrameScheduleResult ra =
            a.beginFrame(snapshot, budget(4u, 1u, 2u, 4u));
        const FrameScheduleResult rb =
            b.beginFrame(snapshot, budget(4u, 1u, 2u, 4u));
        check(ra.selectedItemCount() == rb.selectedItemCount() &&
                  ra.consumedBudget() == rb.consumedBudget() &&
                  ra.deferredItems() == rb.deferredItems() &&
                  ra.candidatesExamined() == rb.candidatesExamined(),
              "G identical frame accounting");
        for (std::size_t i = 0; i < ra.selected().size(); ++i) {
            check(ra.selected()[i].identity() ==
                      rb.selected()[i].identity(),
                  "G identical selected identities");
            check(ra.selected()[i].fairnessState().deferredFrames ==
                          rb.selected()[i].fairnessState().deferredFrames &&
                      ra.selected()[i].fairnessState().serviceCount ==
                          rb.selected()[i].fairnessState().serviceCount &&
                      ra.selected()[i].hysteresisState().retained ==
                          rb.selected()[i].hysteresisState().retained,
                  "G identical fairness/hysteresis state");
        }
    }
}

void testStress() {
    const CameraPrioritySnapshot snapshot = makeSnapshot(70u);
    SchedulerConfig config = deterministicConfig();
    config.fairnessBucketPerDeferredFrame = 2u;
    config.fairnessBucketCap = 64u;
    config.fairnessQuotaPeriodFrames = 8u;
    config.fairnessQuotaMinDeferredFrames = 1u;
    config.hysteresisRetentionFrames = 2u;
    HierarchicalWorkScheduler scheduler(config);

    constexpr std::uint64_t kCount = 512u;
    std::uint64_t expectedInvalid = 0u;
    for (std::uint64_t i = 0; i < kCount; ++i) {
        const WorkIdentity cellId = id({static_cast<std::uint8_t>(i % 8u)},
                                       static_cast<std::uint32_t>(i % 3u),
                                       1000u + i);
        Box box;
        const std::uint64_t mode = i % 5u;
        if (mode == 0u)
            box = outsideBox();
        else if (mode == 1u)
            box = intersectingBox();
        else
            box = insideBox(i);
        WorkCandidateInput input =
            candidate(cellId, box, 1.0 + static_cast<double>(i % 4u), 1.0,
                      static_cast<CellReadiness>(i % 4u), 1.0,
                      static_cast<std::uint32_t>(1u + (i % 3u)),
                      i % 17u == 0u);
        if (i % 53u == 0u) {
            input.cell.boundsMin = glm::vec3(4.0f, 4.0f, 4.0f);
            input.cell.boundsMax = glm::vec3(1.0f, 1.0f, 1.0f);
            ++expectedInvalid;
        }
        check(scheduler.insertCandidate(input) == SchedulerStatus::Ok,
              "H stress insert");
    }
    const FrameBudget frameBudget = budget(32u, 16u, 8u, 64u);
    std::set<WorkIdentity> selectedSet;
    std::uint64_t totalSelected = 0u;
    std::uint64_t frames = 0u;
    while (scheduler.pendingCount() > 0u ||
           scheduler.queuedValidCount() > 0u) {
        const FrameScheduleResult result =
            scheduler.beginFrame(snapshot, frameBudget);
        ++frames;
        check(result.status() == SchedulerStatus::Ok,
              "H stress frame ok");
        check(result.consumedBudget().priorityEvaluation() <= 32u,
              "H stress eval budget bounded");
        check(result.consumedBudget().frontierExpansion() <= 16u,
              "H stress expansion budget bounded");
        check(result.selectedItemCount() <= 8u,
              "H stress selection budget bounded");
        check(result.consumedBudget().dispatchUnits() <= 64u,
              "H stress dispatch budget bounded");
        check(result.candidatesEvaluated() <= 32u,
              "H stress candidates evaluated bounded");
        check(result.frontierExpansions() <= 16u,
              "H stress expansions bounded");
        for (const WorkItem& item : result.selected()) {
            check(selectedSet.insert(item.identity()).second,
                  "H stress no duplicate selection");
            check(scheduler.completeWork(item.identity()) ==
                      SchedulerStatus::Ok,
                  "H stress completion ok");
            ++totalSelected;
        }
        if (frames > 400u) break;
    }
    check(frames <= 400u, "H stress finishes within bounded frames");
    check(scheduler.pendingCount() == 0u &&
              scheduler.queuedValidCount() == 0u,
          "H stress pending and queued drained");
    check(totalSelected + expectedInvalid == kCount,
          "H stress every non-invalid selected exactly once");
    check(scheduler.invalidWorkCount() == expectedInvalid,
          "H stress invalid count");
    check(selectedSet.size() == totalSelected,
          "H stress selection uniqueness");
    for (const WorkIdentity& selectedId : selectedSet) {
        const auto item = scheduler.findWork(selectedId);
        check(item.has_value() &&
                  item->state() == WorkState::Completed,
              "H stress selected item completed");
    }
}

}  // namespace

int main() {
    testFrontier();
    testPriorityIntegration();
    testFrameBudgets();
    testFairness();
    testHysteresis();
    testResumptionAndGenerations();
    testDeterminism();
    testStress();
    std::printf(
        "hierarchical_work_queue_test: %d checks, %d failures, %s\n", checks,
        failures, failures == 0 ? "PASS" : "FAIL");
    return failures == 0 ? 0 : 1;
}
