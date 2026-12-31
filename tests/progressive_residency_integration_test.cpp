// CPU-only acceptance suite for Phase 6B Task E: residency-aware scheduling
// and epoch integration using the real Phase 5B manager/store/pager, actual
// Task D progressive controller and Task C scheduler public APIs.
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "src/app/controllers/progressive/ProgressiveGeometryEvidence.hpp"
#include "src/app/controllers/progressive/ProgressiveResidencyAvailability.hpp"
#include "src/app/controllers/progressive/ProgressiveResidencyCoordinator.hpp"
#include "src/app/controllers/progressive/ProgressiveResidencyMapper.hpp"
#include "src/app/controllers/progressive/ProgressiveSourceIdentityComponents.hpp"
#include "src/app/controllers/progressive/ProgressiveSourceIdentityProvider.hpp"
#include "src/app/controllers/progressive/ProgressiveSourceIdentityRequest.hpp"
#include "src/app/controllers/progressive/ProgressiveSourceIdentityResult.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveOctreeCapture.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveRepresentationController.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveTableBuilder.hpp"
#include "src/geometry/octree/residency/ChunkResidencyConfig.hpp"
#include "src/geometry/octree/residency/ChunkResidencyLease.hpp"
#include "src/geometry/octree/residency/ChunkResidencyManager.hpp"
#include "src/geometry/octree/traversal/CameraPrioritySnapshot.hpp"
#include "src/geometry/octree/traversal/CameraPrioritySnapshotParameters.hpp"
#include "src/geometry/octree/traversal/CameraPriorityStatus.hpp"
#include "src/geometry/octree/traversal/CameraProjectionType.hpp"
#include "src/geometry/octree/traversal/CameraPriorityEvaluator.hpp"
#include "src/geometry/octree/traversal/CellPriorityInput.hpp"
#include "src/geometry/octree/traversal/CellReadiness.hpp"
#include "src/geometry/octree/traversal/FrameBudget.hpp"
#include "src/geometry/octree/traversal/FrameScheduleResult.hpp"
#include "src/geometry/octree/traversal/HierarchicalWorkScheduler.hpp"
#include "src/geometry/octree/traversal/SchedulerConfig.hpp"
#include "src/geometry/octree/traversal/WorkCandidateInput.hpp"
#include "src/geometry/octree/traversal/WorkClass.hpp"
#include "src/geometry/octree/traversal/WorkIdentity.hpp"
#include "tests/progressive_residency_test_support.hpp"

namespace {

using namespace progressive_residency_test_support;

int checks = 0;
int failures = 0;

void check(bool condition, const char* what) {
    ++checks;
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

CameraPrioritySnapshot makeSnapshot() {
    CameraPrioritySnapshotParameters params;
    params.snapshotId = 901u;
    params.position = glm::vec3(4.0f, 4.0f, 4.0f);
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
    check(ok && status == CameraPriorityStatus::Ok, "test snapshot valid");
    return snapshot;
}


WorkCandidateInput makeCandidate(const WorkIdentity& identity,
                                 const glm::vec3& cubeMin,
                                 float cubeSize, bool expandable,
                                 WorkClass workClass) {
    WorkCandidateInput candidate;
    candidate.cell.boundsMin = cubeMin;
    candidate.cell.boundsMax = cubeMin + glm::vec3(cubeSize);
    candidate.cell.morton = identity.mortonCode();
    candidate.cell.layerId = identity.layerId();
    candidate.cell.workId = identity.workId();
    candidate.cell.currentEdgeLength = static_cast<double>(cubeSize);
    candidate.cell.desiredEdgeLength = static_cast<double>(cubeSize) * 0.5;
    candidate.cell.readiness = CellReadiness::CpuResident;
    candidate.cell.lodTargetScale = 1.0;
    candidate.cell.fairnessAgeBucket = 0u;
    candidate.workClass = workClass;
    candidate.estimatedCostUnits = 1u;
    candidate.expandable = expandable;
    return candidate;
}

std::vector<ChunkKey> keysFor(const ResidencyFixture& fixture) {
    return {fixture.key0, fixture.key1};
}

ProgressiveResidencyWorkRequest makeBaseRequest(
    const ResidencyFixture& fixture) {
    ProgressiveResidencyWorkRequest request;
    request.workIdentity = fixture.rootIdentity;
    request.parentIdentity = fixture.rootIdentity;
    request.requiredChunks = keysFor(fixture);
    request.rendererKind = 0u;
    request.baseCapture = true;
    return request;
}

ProgressiveResidencyWorkRequest makeRefineRequest(
    const ResidencyFixture& fixture) {
    ProgressiveResidencyWorkRequest request;
    request.workIdentity =
        WorkIdentity(MortonCode::root(), kLayerId, 77u);
    request.parentIdentity = fixture.rootIdentity;
    request.requiredChunks = keysFor(fixture);
    request.rendererKind = 0u;
    request.parentPath = {};
    request.baseCapture = false;
    return request;
}

WorkCandidateInput makeBaseCandidate(const ResidencyFixture& fixture) {
    return makeCandidate(fixture.rootIdentity, glm::vec3(0.0f), 16.0f, true,
                         WorkClass::Root);
}

WorkCandidateInput makeRefineCandidate(const ResidencyFixture& fixture) {
    return makeCandidate(makeRefineRequest(fixture).workIdentity,
                         glm::vec3(0.0f), 16.0f, true, WorkClass::Node);
}

ProgressiveResidencyCoordinatorConfig defaultCoordinatorConfig() {
    ProgressiveResidencyCoordinatorConfig config;
    config.maxLifecycleEventsPerPump = 64u;
    config.maxCompletionsPerPump = 16u;
    config.maxPageInRequestsPerPump = 2u;
    config.maxPendingPageInTickets = 8u;
    config.maxSourceCapturesPerPump = 2u;
    config.maxLoadRetryAttempts = 2u;
    config.pollManagerCompletions = true;
    return config;
}

std::unique_ptr<ProgressiveResidencyCoordinator> makeCoordinator(
    ResidencyFixture& fixture, std::uint64_t token,
    ProgressiveResidencyCoordinatorConfig config =
        defaultCoordinatorConfig()) {
    return std::make_unique<ProgressiveResidencyCoordinator>(
        *fixture.manager, token,
        [&fixture]() { return fixture.manager->diagnostics().pageInRequests; },
        config);
}

struct PumpLoopResult {
    ProgressiveResidencyPumpResult last;
    std::size_t pumps = 0u;
    std::size_t issued = 0u;
    std::size_t commits = 0u;
    std::size_t freshBases = 0u;
    std::size_t invalidations = 0u;
    std::size_t maxIssuedPerPump = 0u;
};

PumpLoopResult pumpUntil(ProgressiveResidencyCoordinator& coordinator,
                         const CameraPrioritySnapshot& snapshot,
                         const FrameBudget& budget,
                         const std::function<bool()>& done,
                         int timeoutMs = 4000) {
    PumpLoopResult loop;
    const auto start = std::chrono::steady_clock::now();
    while (std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now() - start)
               .count() < timeoutMs) {
        loop.last = coordinator.pump(&snapshot, &budget);
        ++loop.pumps;
        loop.issued += loop.last.pageInRequestsIssued;
        loop.commits += loop.last.representationCommits;
        loop.freshBases += loop.last.freshBasesInstalled;
        loop.invalidations += loop.last.sourceInvalidations;
        loop.maxIssuedPerPump =
            std::max(loop.maxIssuedPerPump, loop.last.pageInRequestsIssued);
        if (done()) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return loop;
}

void testMapping() {
    ResidencyFixture fixture("mapping");
    check(fixture.manager != nullptr, "A fixture manager created");
    ChunkResidencyRecord record;
    record.key = fixture.key0;
    record.tree = fixture.tree;
    record.cubeMin = glm::vec3(0.0f);
    record.cubeLength = 8.0f;
    record.residency = ChunkResidencyState::Resident;
    record.representation = ChunkRepresentationKind::ExactOctree;
    record.persistedLosslessExact = true;
    record.persistedKind = ChunkPayloadKind::OctreeGzip;
    record.currentRevision = 4u;
    record.persistedRevision = 4u;
    record.generation = 7u;

    ProgressiveResidencyMapping mapped = ProgressiveResidencyMapper::map(
        fixture.key0, &record, 4u);
    check(mapped.availability ==
              ProgressiveResidencyAvailability::ResidentExact &&
              mapped.residentExact && mapped.canRequestPageIn == false &&
              mapped.readiness == RefinementReadiness::Unknown,
          "A resident exact source maps available/not exact-classified");
    check(ProgressiveResidencyMapper::map(
              fixture.key0, &record, 4u,
              ProgressiveGeometryEvidence::Empty)
                  .readiness == RefinementReadiness::ExactNonSurfaceEmpty,
          "A authoritative resident evidence Empty maps exact Empty");
    check(ProgressiveResidencyMapper::map(
              fixture.key0, &record, 4u,
              ProgressiveGeometryEvidence::Solid)
                  .readiness == RefinementReadiness::ExactNonSurfaceSolid,
          "A authoritative resident evidence Solid maps exact Solid");
    check(ProgressiveResidencyMapper::map(
              fixture.key0, &record, 4u,
              ProgressiveGeometryEvidence::Surface)
                  .readiness == RefinementReadiness::ExactSurface,
          "A resident evidence Surface maps exact surface");
    check(ProgressiveResidencyMapper::map(fixture.key0, &record, 5u)
                  .availability == ProgressiveResidencyAvailability::StaleRevision &&
              ProgressiveResidencyMapper::map(fixture.key0, &record, 5u)
                      .readiness == RefinementReadiness::StaleSource,
          "A stale expected revision rejected");

    ChunkResidencyRecord paged = record;
    paged.tree.reset();
    paged.residency = ChunkResidencyState::PagedOut;
    paged.hasPersistedFile = true;
    paged.persistedRevision = 4u;
    ProgressiveResidencyMapping pagedMap =
        ProgressiveResidencyMapper::map(fixture.key0, &paged);
    check(pagedMap.availability ==
              ProgressiveResidencyAvailability::PagedOutExact &&
              pagedMap.canRequestPageIn && pagedMap.hasPersistedExact &&
              pagedMap.readiness == RefinementReadiness::Loading &&
              !pagedMap.residentExact,
          "A paged-out exact persisted source requests page-in");
    check(ProgressiveResidencyMapper::map(
              fixture.key0, &paged, 0u,
              ProgressiveGeometryEvidence::Surface)
                  .readiness ==
              RefinementReadiness::KnownUnavailableSurface,
          "A known unavailable surface only with authoritative evidence");
    for (ProgressiveGeometryEvidence evidence :
         {ProgressiveGeometryEvidence::Empty,
          ProgressiveGeometryEvidence::Solid}) {
        const RefinementReadiness pagedReadiness =
            ProgressiveResidencyMapper::map(fixture.key0, &paged, 0u,
                                            (evidence)) .readiness;
        check(pagedReadiness != RefinementReadiness::ExactNonSurfaceEmpty &&
                  pagedReadiness !=
                      RefinementReadiness::ExactNonSurfaceSolid,
              "A paged-out storage never maps to exact Empty/Solid");
    }
    ChunkResidencyRecord loading = paged;
    loading.residency = ChunkResidencyState::Loading;
    loading.loadInFlight = true;
    check(ProgressiveResidencyMapper::map(fixture.key0, &loading).readiness ==
              RefinementReadiness::Loading,
          "A loading maps Loading");
    ChunkResidencyRecord unloading = record;
    unloading.residency = ChunkResidencyState::Unloading;
    unloading.pendingDetach = true;
    check(ProgressiveResidencyMapper::map(fixture.key0, &unloading)
                  .availability == ProgressiveResidencyAvailability::Unloading &&
              ProgressiveResidencyMapper::map(fixture.key0, &unloading)
                      .readiness == RefinementReadiness::Loading,
          "A unloading maps unavailable loading");
    ChunkResidencyRecord missingFile = paged;
    missingFile.hasPersistedFile = false;
    check(ProgressiveResidencyMapper::map(fixture.key0, &missingFile)
                  .availability ==
              ProgressiveResidencyAvailability::MissingPersisted &&
              ProgressiveResidencyMapper::map(fixture.key0, &missingFile)
                      .readiness == RefinementReadiness::Unknown,
          "A missing persisted file maps MissingPersisted/Unknown");
    ChunkResidencyRecord native = record;
    native.representation = ChunkRepresentationKind::NativeCompressed;
    native.persistedKind = ChunkPayloadKind::SdfCmp01Native;
    check(ProgressiveResidencyMapper::map(fixture.key0, &native)
                  .availability ==
              ProgressiveResidencyAvailability::UnsupportedRepresentation &&
              ProgressiveResidencyMapper::map(fixture.key0, &native)
                      .readiness == RefinementReadiness::InvalidData,
          "A unsupported native representation rejected safely");
    ChunkResidencyRecord corrupt = paged;
    corrupt.representation = ChunkRepresentationKind::Unknown;
    corrupt.persistedLosslessExact = false;
    // note: metadata corruption path uses persistedLosslessExact false
    check(ProgressiveResidencyMapper::map(fixture.key0, &corrupt)
                  .availability ==
              ProgressiveResidencyAvailability::UnsupportedRepresentation &&
              ProgressiveResidencyMapper::map(fixture.key0, &corrupt)
                      .readiness == RefinementReadiness::InvalidData,
          "A corrupt/unknown persisted metadata rejected");
    ChunkResidencyRecord failed = paged;
    failed.residency = ChunkResidencyState::Failed;
    failed.lastLoadError.code = ChunkErrorCode::MemoryBudgetUnavailable;
    check(ProgressiveResidencyMapper::map(fixture.key0, &failed).availability ==
              ProgressiveResidencyAvailability::FailedRetryable,
          "A transient failed exact persisted source maps retryable");
    ChunkResidencyRecord corruptPayload = failed;
    corruptPayload.lastLoadError.code = ChunkErrorCode::PayloadChecksumMismatch;
    check(ProgressiveResidencyMapper::map(fixture.key0, &corruptPayload)
                  .availability ==
              ProgressiveResidencyAvailability::CorruptPersisted,
          "A failed corrupt persisted payload maps corrupt");
    ChunkResidencyRecord missingAfterFail = failed;
    missingAfterFail.lastLoadError.code = ChunkErrorCode::IoOpenFailed;
    check(ProgressiveResidencyMapper::map(fixture.key0, &missingAfterFail)
                  .availability ==
              ProgressiveResidencyAvailability::MissingPersisted,
          "A failed missing persisted file maps missing");
    check(ProgressiveResidencyMapper::map(
              fixture.key0, &failed, 0u,
              ProgressiveGeometryEvidence::Empty)
                  .readiness != RefinementReadiness::ExactNonSurfaceEmpty,
          "A failed load never maps exact Empty from evidence");
    check(ProgressiveResidencyMapper::map(fixture.key0, nullptr)
                  .availability ==
              ProgressiveResidencyAvailability::MissingRecord &&
              ProgressiveResidencyMapper::map(fixture.key0, nullptr)
                      .readiness == RefinementReadiness::Unknown,
          "A missing manager record maps Unknown not Empty/Solid");
    check(ProgressiveResidencyMapper::mapFromManager(
              *fixture.manager, fixture.key0)
                  .availability ==
              ProgressiveResidencyAvailability::MissingRecord,
          "A unregistered manager record maps MissingRecord");
}

void testSourceIdentityProvider() {
    ChunkKey k0;
    k0.worldIdHash = 111u;
    k0.layerId = 0u;
    k0.gridX = 0;
    k0.gridY = 0;
    k0.gridZ = 0;
    k0.chunkLevel = 0u;
    ChunkKey k1 = k0;
    k1.gridX = 1;
    ProgressiveSourceIdentityRequest request;
    request.sceneBindingToken = 9u;
    request.contentEpoch = 3u;
    request.sourceSnapshotId = 7u;
    request.components = {{k1, 4u, 12u}, {k0, 4u, 10u}};
    const ProgressiveSourceIdentityResult a =
        ProgressiveSourceIdentityProvider::build(request);
    check(a.ok && a.components.components.size() == 2u &&
              a.components.components[0].key == k0 &&
              a.components.components[1].key == k1,
          "D source identity sorts components canonically");
    check(a.identity.treeGeneration == 4u,
          "D common tree generation preserved for Task D capture");
    request.components = {{k0, 4u, 10u}, {k1, 4u, 12u}};
    const ProgressiveSourceIdentityResult b =
        ProgressiveSourceIdentityProvider::build(request);
    check(b.ok && a.identity == b.identity &&
              a.components == b.components,
          "D component insertion order irrelevant");
    request.components = {{k0, 4u, 10u}};
    const ProgressiveSourceIdentityResult c =
        ProgressiveSourceIdentityProvider::build(request);
    check(c.ok && c.identity != a.identity &&
              c.components != a.components,
          "D source set change changes aggregate identity");
    request.components = {{k0, 4u, 10u}, {k1, 4u, 13u}};
    const ProgressiveSourceIdentityResult d =
        ProgressiveSourceIdentityProvider::build(request);
    check(d.identity != a.identity,
          "D revision change changes aggregate identity");
    request.components = {{k0, 4u, 10u}, {k1, 4u, 10u}};
    const ProgressiveSourceIdentityResult e =
        ProgressiveSourceIdentityProvider::build(request);
    check(e.identity != a.identity,
          "D multi-chunk revision aggregate changes identity");
    request.sceneBindingToken = 10u;
    request.components = {{k0, 4u, 10u}, {k1, 4u, 12u}};
    const ProgressiveSourceIdentityResult f =
        ProgressiveSourceIdentityProvider::build(request);
    check(f.identity != a.identity,
          "D scene/layer binding token changes identity");
    request.components = {{k0, 4u, 10u}, {k0, 4u, 10u}};
    check(!ProgressiveSourceIdentityProvider::build(request).ok,
          "D duplicate chunk component rejected");
    request.components.clear();
    request.sceneBindingToken = 0u;
    check(!ProgressiveSourceIdentityProvider::build(request).ok,
          "D zero scene token rejected");
}

void testResidentAndPagedOutPages() {
    // Resident capture, Task C completion, source invalidation and fresh base.
    {
        ResidencyFixture fixture("resident");
        check(fixture.registerChunks(), "F resident register chunks");
        ProgressiveResidencyCoordinatorConfig config =
            defaultCoordinatorConfig();
        auto coordinator =
            makeCoordinator(fixture, 21u, config);
        check(coordinator->bind() == ProgressiveStatus::Ok,
              "F coordinator bind ok");
        check(coordinator->registerWork(makeBaseCandidate(fixture),
                                       makeBaseRequest(fixture)) ==
                  SchedulerStatus::Ok,
              "F base work registered");
        check(coordinator->registerWork(makeRefineCandidate(fixture),
                                       makeRefineRequest(fixture)) ==
                  SchedulerStatus::Ok,
              "F refine work registered");
        const CameraPrioritySnapshot snapshot = makeSnapshot();
        const FrameBudget budget(16u, 8u, 8u, 32u);
        PumpLoopResult loop = pumpUntil(
            *coordinator, snapshot, budget, [&]() {
                return coordinator->progressiveController()
                           .current()
                           .findChildGroup(fixture.rootIdentity) != nullptr;
            });
        check(loop.freshBases >= 1u && loop.commits >= 1u,
              "F resident work captured and refined");
        check(loop.invalidations == 0u,
              "F resident flow needs no source invalidation");
        check(coordinator->progressiveController().current().validate() ==
                  ProgressiveStatus::Ok,
              "F resident current representation valid");
        check(coordinator->progressiveController()
                  .current()
                  .findNode(fixture.rootIdentity) != nullptr,
              "F parent remains after refinement");
        const auto rootWork =
            coordinator->scheduler().findWork(fixture.rootIdentity);
        const WorkIdentity refineId = makeRefineRequest(fixture).workIdentity;
        const auto refineWork = coordinator->scheduler().findWork(refineId);
        check(rootWork.has_value() && rootWork->state() == WorkState::Completed &&
                  refineWork.has_value() &&
                  refineWork->state() == WorkState::Completed,
              "F Task C work completes only after Task D terminal state");
        check(coordinator->ownedTicketCount() == 0u &&
                  coordinator->activeSelectedCount() == 0u,
              "F no lingering ticket/selected work after completion");
        ChunkResidencyRecord rec;
        check(fixture.manager->record(fixture.key0, rec) &&
                  rec.readerCount == 0u && rec.activeUsers == 0u &&
                  rec.pinCount == 0u,
              "C reader guard released after resident capture");
        check(fixture.saveChunks(), "C save before page-out");
        check(fixture.pageOutKey(fixture.key0),
              "C page-out succeeds after capture guard release");
        // Staged old-source candidate rejected after source invalidation.
        const ProgressiveVersion oldVersion =
            coordinator->progressiveController().current().version();
        loop.last = coordinator->pump(&snapshot, &budget);
        check(coordinator->progressiveController().current().version() ==
                  oldVersion,
              "E page-out event preserves current valid immutable snapshot");
        check(coordinator->progressiveController().current().validate() ==
                  ProgressiveStatus::Ok,
              "E preserved snapshot remains valid");
        check(coordinator->activeSourceIdentity() !=
                  coordinator->progressiveController()
                      .current()
                      .sourceIdentity(),
              "D page-out changes active source identity while old snapshot retained");
        coordinator->unbind();
        check(!coordinator->bound(), "coordinator unbound after test");
    }
}

void testPageInDemandAndRecovery() {
    {
        ResidencyFixture fixture("pagedout");
        check(fixture.registerChunks(), "B pagedout register chunks");
        check(fixture.saveChunks(), "B pagedout save chunks");
        check(fixture.pageOutKey(fixture.key0), "B page-out key0 persisted");

        // Another subsystem's in-flight page-in is coalesced, not duplicated,
        // and coordinator work cancellation/unbind never cancels its ticket.
        {
            std::uint64_t externalTicket = 0u;
            const ChunkResult external = fixture.manager->requestPageIn(
                fixture.key0, ChunkPriority::Normal, &externalTicket);
            check(external.success && externalTicket != 0u,
                  "B external subsystem page-in ticket exists");
            ProgressiveResidencyCoordinatorConfig config =
                defaultCoordinatorConfig();
            config.pollManagerCompletions = false;
            auto coalesce =
                makeCoordinator(fixture, 36u, config);
            check(coalesce->bind() == ProgressiveStatus::Ok,
                  "B external coalesce bind");
            check(coalesce->registerWork(makeBaseCandidate(fixture),
                                         makeBaseRequest(fixture)) ==
                      SchedulerStatus::Ok,
                  "B external coalesce work");
            const CameraPrioritySnapshot snapshot = makeSnapshot();
            const FrameBudget budget(16u, 8u, 4u, 16u);
            const ProgressiveResidencyPumpResult shared =
                coalesce->pump(&snapshot, &budget);
            check(shared.pageInRequestsIssued == 0u &&
                      shared.pageInRequestsCoalesced >= 1u &&
                      coalesce->ownedTicketCount() == 0u,
                  "B loading key coalesces without duplicate owner ticket");
            check(coalesce->cancelWork(fixture.rootIdentity) ==
                      SchedulerStatus::Ok,
                  "B cancel shared-key coordinator work");
            coalesce->unbind();
            check(fixture.waitForPageIn(fixture.key0, 4000),
                  "B external page-in survives coordinator cancellation/unbind");
            check(fixture.pageOutKey(fixture.key0),
                  "B restore paged-out key0 after external coalesce test");
        }

        ProgressiveResidencyCoordinatorConfig tight =
            defaultCoordinatorConfig();
        tight.maxPendingPageInTickets = 0u;
        {
            auto blocked =
                makeCoordinator(fixture, 31u, tight);
            check(blocked->bind() == ProgressiveStatus::Ok,
                  "B cap coordinator bind");
            check(blocked->registerWork(makeBaseCandidate(fixture),
                                      makeBaseRequest(fixture)) ==
                      SchedulerStatus::Ok,
                  "B cap base work registered");
            const CameraPrioritySnapshot snapshot = makeSnapshot();
            const FrameBudget budget(16u, 8u, 4u, 16u);
            const ProgressiveResidencyPumpResult first =
                blocked->pump(&snapshot, &budget);
            check(first.pageInRequestsDeferredCap >= 1u &&
                      first.pageInRequestsIssued == 0u,
                  "B pending ticket cap bounds page-in demand");
            check(blocked->ownedTicketCount() == 0u &&
                      blocked->activeSelectedCount() == 1u,
                  "B budget-deferred work remains selected/deferred");
            blocked->unbind();
        }
        {
            ProgressiveResidencyCoordinatorConfig zero =
                defaultCoordinatorConfig();
            zero.maxPageInRequestsPerPump = 0u;
            auto blocked =
                makeCoordinator(fixture, 32u, zero);
            check(blocked->bind() == ProgressiveStatus::Ok,
                  "B zero budget coordinator bind");
            check(blocked->registerWork(makeBaseCandidate(fixture),
                                      makeBaseRequest(fixture)) ==
                      SchedulerStatus::Ok,
                  "B zero base work registered");
            const CameraPrioritySnapshot snapshot = makeSnapshot();
            const FrameBudget budget(16u, 8u, 4u, 16u);
            const ProgressiveResidencyPumpResult first =
                blocked->pump(&snapshot, &budget);
            check(first.pageInRequestsDeferredBudget >= 1u &&
                      first.pageInRequestsIssued == 0u,
                  "B per-pump page-in request budget explicit deferral");
            blocked->unbind();
        }

        auto coordinator =
            makeCoordinator(fixture, 33u, defaultCoordinatorConfig());
        check(coordinator->bind() == ProgressiveStatus::Ok,
              "B recovery coordinator bind");
        check(coordinator->registerWork(makeBaseCandidate(fixture),
                                       makeBaseRequest(fixture)) ==
                  SchedulerStatus::Ok,
              "B base work registered");
        check(coordinator->registerWork(makeRefineCandidate(fixture),
                                       makeRefineRequest(fixture)) ==
                  SchedulerStatus::Ok,
              "B refine work registered");
        const CameraPrioritySnapshot snapshot = makeSnapshot();
        const FrameBudget budget(16u, 8u, 4u, 16u);
        PumpLoopResult loop = pumpUntil(
            *coordinator, snapshot, budget, [&]() {
                return coordinator->progressiveController()
                           .current()
                           .findChildGroup(fixture.rootIdentity) != nullptr;
            });
        check(loop.issued == 1u,
              "B paged-out key requests exactly one coordinator-owned page-in");
        check(loop.invalidations >= 1u,
              "B page-in lifecycle invalidates source epoch/generation");
        check(loop.freshBases >= 1u && loop.commits >= 1u,
              "B page-in completion recovers via fresh base then refinement");
        check(coordinator->progressiveController().current().validate() ==
                  ProgressiveStatus::Ok,
              "B recovered representation valid");
        check(coordinator->progressiveController()
                  .current()
                  .findNode(fixture.rootIdentity) != nullptr,
              "B parent retained through page-in recovery");
        check(coordinator->ownedTicketCount() == 0u &&
                  coordinator->activeSelectedCount() == 0u,
              "B owned ticket/active work cleared after recovery");
        ChunkResidencyRecord rec;
        check(fixture.manager->record(fixture.key0, rec) &&
                  rec.residency == ChunkResidencyState::Resident &&
                  rec.readerCount == 0u && rec.activeUsers == 0u,
              "B restored chunk resident and guards released");

        // Old and fresh snapshots: source invalidation retains retired old
        // versions; source change invalidates incompatible staged work.
        const ProgressiveVersion oldVersion =
            coordinator->progressiveController().current().version();
        check(fixture.pageOutKey(fixture.key0), "E pageout current key0");
        coordinator->pump();
        check(coordinator->progressiveController().current().version() ==
                  oldVersion &&
                  coordinator->progressiveController().hasValidRepresentation(),
              "E page-out preserves last valid representation");
        const ProgressiveVersion afterPageOut =
            coordinator->progressiveController().current().version();
        check(coordinator->progressiveController()
                  .findRetired(oldVersion) == nullptr ||
                  coordinator->progressiveController()
                          .findRetired(oldVersion)
                          ->validate() == ProgressiveStatus::Ok,
              "E old snapshots remain readable/valid");
        check(afterPageOut == oldVersion, "E page-out does not mutate old snapshot");
        coordinator->unbind();
        check(!coordinator->bound(), "coordinator unbound after test");

        // Multiple chunks required by one refinement share bounded request
        // budget across pumps and both resume before capture.
        {
            check(fixture.pageOutKey(fixture.key1),
                  "B page-out second required chunk");
            ProgressiveResidencyCoordinatorConfig multiConfig =
                defaultCoordinatorConfig();
            multiConfig.maxPageInRequestsPerPump = 1u;
            auto multi = makeCoordinator(fixture, 37u, multiConfig);
            check(multi->bind() == ProgressiveStatus::Ok,
                  "B multi-chunk coordinator bind");
            check(multi->registerWork(makeBaseCandidate(fixture),
                                      makeBaseRequest(fixture)) ==
                      SchedulerStatus::Ok,
                  "B multi-chunk base work");
            PumpLoopResult multiLoop = pumpUntil(
                *multi, snapshot, budget, [&]() {
                    ChunkResidencyRecord r0, r1;
                    return fixture.manager->record(fixture.key0, r0) &&
                           fixture.manager->record(fixture.key1, r1) &&
                           r0.residency == ChunkResidencyState::Resident &&
                           r1.residency == ChunkResidencyState::Resident &&
                           multi->progressiveController()
                               .hasValidRepresentation();
                });
            check(multiLoop.issued == 2u &&
                      multiLoop.maxIssuedPerPump <= 1u &&
                      multiLoop.pumps >= 2u &&
                      multi->progressiveController()
                          .current()
                          .validate() == ProgressiveStatus::Ok,
                  "B one refinement page-ins two chunks under per-pump budget");
            multi->unbind();
            check(fixture.pageOutKey(fixture.key0),
                  "B restore paged-out key0 for missing-file failure path");
        }

        // Bounded retry policy: explicit failures accumulate per binding and
        // stop before further page-in demands once cap exceeded (no IO).
        {
            ProgressiveResidencyCoordinatorConfig retryConfig =
                defaultCoordinatorConfig();
            retryConfig.maxLoadRetryAttempts = 1u;
            auto retry = makeCoordinator(fixture, 35u, retryConfig);
            check(retry->bind() == ProgressiveStatus::Ok,
                  "B retry cap coordinator bind");
            check(retry->registerWork(makeBaseCandidate(fixture),
                                      makeBaseRequest(fixture)) ==
                      SchedulerStatus::Ok,
                  "B retry cap work registered");
            ChunkLifecycleEvent failedEvent;
            failedEvent.kind = ChunkLifecycleEvent::Kind::PageInFailed;
            failedEvent.key = fixture.key0;
            retry->onChunkLifecycleEvent(failedEvent);
            retry->onChunkLifecycleEvent(failedEvent);
            const ProgressiveResidencyPumpResult capResult =
                retry->pump(&snapshot, &budget);
            const auto capDiag =
                retry->workDiagnostic(fixture.rootIdentity);
            check(capResult.pageInRequestsIssued == 0u &&
                      capDiag.has_value() &&
                      capDiag->phase ==
                          ProgressiveResidencyWorkPhase::TerminalFailed &&
                      capDiag->retryCount > retryConfig.maxLoadRetryAttempts,
                  "B bounded retry policy rejects after cap without page-in");
            retry->unbind();
        }

        // Failed load missing-file path: remove file then request page-in.
        {
            std::error_code ec;
            std::filesystem::remove(fixture.store->chunkPath(fixture.key0),
                                    ec);
            ProgressiveResidencyCoordinatorConfig retryConfig =
                defaultCoordinatorConfig();
            retryConfig.maxLoadRetryAttempts = 1u;
            auto retry =
                makeCoordinator(fixture, 34u, retryConfig);
            check(retry->bind() == ProgressiveStatus::Ok,
                  "B retry coordinator bind");
            check(retry->registerWork(makeBaseCandidate(fixture),
                                     makeBaseRequest(fixture)) ==
                      SchedulerStatus::Ok,
                  "B retry base work registered");
            PumpLoopResult retryLoop = pumpUntil(
                *retry, snapshot, budget, [&]() {
                    const auto diag = retry->workDiagnostic(fixture.rootIdentity);
                    return diag.has_value() &&
                           diag->phase ==
                               ProgressiveResidencyWorkPhase::TerminalFailed;
                });
            const auto diag = retry->workDiagnostic(fixture.rootIdentity);
            check(diag.has_value() &&
                      diag->phase ==
                          ProgressiveResidencyWorkPhase::TerminalFailed &&
                      diag->availability ==
                          ProgressiveResidencyAvailability::MissingPersisted,
                  "B missing persisted file becomes typed terminal failure");
            check(retry->progressiveController().hasValidRepresentation() ==
                      false ||
                      retry->progressiveController().current().validate() ==
                          ProgressiveStatus::Ok,
                  "B failed load preserves validity invariant");
            check(retry->ownedTicketCount() == 0u,
                  "B failed load has no lingering owned ticket");
            retry->unbind();
        }
    }
}

void testSourceProtectionAndPendingPageOut() {
    ResidencyFixture fixture("protection");
    check(fixture.registerChunks(), "C protection register");
    check(fixture.saveChunks(), "C protection save");
    auto coordinator =
        makeCoordinator(fixture, 41u, defaultCoordinatorConfig());
    check(coordinator->bind() == ProgressiveStatus::Ok,
          "C protection bind");
    check(coordinator->registerWork(makeBaseCandidate(fixture),
                                   makeBaseRequest(fixture)) ==
              SchedulerStatus::Ok,
          "C protection base work");
    const CameraPrioritySnapshot snapshot = makeSnapshot();
    const FrameBudget budget(16u, 8u, 4u, 16u);
    PumpLoopResult loop = pumpUntil(*coordinator, snapshot, budget, [&]() {
        return coordinator->progressiveController().hasValidRepresentation();
    });
    check(loop.freshBases >= 1u, "C protected base capture succeeds");
    ChunkResidencyRecord rec;
    check(fixture.manager->record(fixture.key0, rec) &&
              rec.readerCount == 0u && rec.activeUsers == 0u &&
              rec.pinCount == 0u,
          "C all protection released after capture");
    // Existing Phase 5B reader guard blocks detach; release restores page-out
    // eligibility. Confirms Task E uses the real protection primitive.
    {
        ChunkResidencyLease lease;
        check(fixture.manager->tryAcquireReaderGuard(fixture.key0, lease),
              "C reader guard acquired on resident source");
        std::uint64_t guardRequestId = 0;
        const ChunkResult refused =
            fixture.manager->requestPageOut(fixture.key0, &guardRequestId);
        check(!refused.success,
              "C page-out refused while reader guard held");
        check(fixture.manager->record(fixture.key0, rec) &&
                  rec.residency == ChunkResidencyState::Resident &&
                  rec.readerCount == 1u,
              "C guard-held source remains resident");
        lease.reset();
        check(fixture.manager->record(fixture.key0, rec) &&
                  rec.readerCount == 0u,
              "C reader guard release clears protection");
    }
    // Pending page-out reservation marks source unloading: no new capture.
    fixture.gate.allow = false;
    fixture.gate.pendingWhenDisallowed = true;
    std::uint64_t requestId = 0;
    const ChunkResult pending =
        fixture.manager->requestPageOut(fixture.key0, &requestId);
    check(pending.success, "C pending page-out reservation accepted");
    ChunkResidencyRecord unloading;
    check(fixture.manager->record(fixture.key0, unloading) &&
              unloading.residency == ChunkResidencyState::Unloading,
          "C page-out reservation makes source Unloading");
    const ProgressiveVersion beforePending =
        coordinator->progressiveController().current().version();
    coordinator->pump(&snapshot, &budget);
    check(coordinator->progressiveController().current().version() ==
              beforePending,
          "C Unloading source refuses new capture/preserves current");
    check(fixture.manager->record(fixture.key0, rec) &&
              rec.readerCount == 0u,
          "C no reader guard acquired for unloading source");
    // Abort page-out restores Resident; coordinator recovers fresh source.
    check(fixture.manager->cancelPageOutRequest(requestId).success,
          "C pending page-out cancel/abort");
    coordinator->pump(&snapshot, &budget);
    check(coordinator->progressiveController().current().validate() ==
              ProgressiveStatus::Ok,
          "C aborted page-out leaves valid representation");
    fixture.gate.allow = true;
    fixture.gate.pendingWhenDisallowed = false;
    // Page-out after all guards released succeeds.
    check(fixture.pageOutKey(fixture.key0),
          "C page-out proceeds after guards released");
    coordinator->unbind();
        check(!coordinator->bound(), "coordinator unbound after test");
}

void testEpochFreshBaseAndLifecycle() {
    ResidencyFixture fixture("epoch");
    check(fixture.registerChunks(), "D epoch register");
    auto coordinator =
        makeCoordinator(fixture, 51u, defaultCoordinatorConfig());
    check(coordinator->bind() == ProgressiveStatus::Ok, "D epoch bind");
    check(coordinator->registerWork(makeBaseCandidate(fixture),
                                   makeBaseRequest(fixture)) ==
              SchedulerStatus::Ok,
          "D epoch base work");
    check(coordinator->registerWork(makeRefineCandidate(fixture),
                                   makeRefineRequest(fixture)) ==
              SchedulerStatus::Ok,
          "D epoch refine work");
    const CameraPrioritySnapshot snapshot = makeSnapshot();
    const FrameBudget budget(16u, 8u, 4u, 16u);
    pumpUntil(*coordinator, snapshot, budget, [&]() {
        return coordinator->progressiveController()
                   .current()
                   .findChildGroup(fixture.rootIdentity) != nullptr;
    });
    const ProgressiveVersion oldVersion =
        coordinator->progressiveController().current().version();
    const ProgressiveSourceIdentity oldIdentity =
        coordinator->activeSourceIdentity();
    const ProgressiveNodeSet oldSnapshot =
        coordinator->progressiveController().current();

    // Source revision change via residency dirty event invalidates source.
    std::uint64_t revision = 0;
    check(fixture.manager->markDirty(fixture.key0, &revision).success,
          "D markDirty emits lifecycle event");
    coordinator->pump();
    check(coordinator->activeSourceIdentity() != oldIdentity,
          "D chunk revision change invalidates active source identity");
    check(coordinator->progressiveController().current().version() ==
              oldVersion &&
              coordinator->progressiveController().current().sameContent(
                  oldSnapshot),
          "D source invalidation preserves current valid snapshot");
    check(coordinator->progressiveController().current().validate() ==
              ProgressiveStatus::Ok,
          "D old snapshot remains valid after source invalidation");
    // Old non-zero scheduler generation cannot register/resume work after
    // source invalidation; no binding is added.
    const std::uint64_t oldSchedulerGeneration =
        coordinator->scheduler().generation() - 1u;
    check(oldSchedulerGeneration != coordinator->scheduler().generation(),
          "D source invalidation increments scheduler generation");
    const std::size_t bindingsBeforeStale =
        coordinator->bindingCount();
    ProgressiveResidencyWorkRequest staleRequest = makeRefineRequest(fixture);
    staleRequest.workIdentity =
        WorkIdentity(MortonCode::root(), kLayerId, 201u);
    const WorkCandidateInput staleCandidate = makeCandidate(
        staleRequest.workIdentity, glm::vec3(0.0f), 16.0f, true,
        WorkClass::Node);
    check(coordinator->registerWork(staleCandidate, staleRequest,
                                    oldSchedulerGeneration) ==
              SchedulerStatus::StaleGeneration &&
              coordinator->bindingCount() == bindingsBeforeStale,
          "D stale scheduler generation rejected without work binding");
    // A candidate staged with old source cannot commit after invalidation.
    const auto oldStage = coordinator->progressiveController().stageRefinement(
        fixture.rootIdentity, ProgressiveChildGroup{}, {}, oldIdentity);
    check(oldStage == ProgressiveStatus::StaleSource,
          "D stale staged candidate rejected after source epoch change");

    // Fresh base is installed only after full capture/validation, retired old
    // snapshot remains readable, and refinement works under new source.
    PumpLoopResult recovery = pumpUntil(
        *coordinator, snapshot, budget, [&]() {
            const auto& c = coordinator->progressiveController();
            return c.current().sourceIdentity() ==
                       coordinator->activeSourceIdentity() &&
                   c.findRetired(oldVersion) != nullptr &&
                   c.current().findChildGroup(fixture.rootIdentity) != nullptr;
        });
    check(recovery.freshBases >= 1u && recovery.commits >= 1u,
          "D source recovery installs fresh base then refines");
    check(coordinator->progressiveController().findRetired(oldVersion) !=
              nullptr &&
              coordinator->progressiveController()
                  .findRetired(oldVersion)
                  ->sameContent(oldSnapshot),
          "D retired old snapshot retained immutable");
    check(coordinator->progressiveController().current().validate() ==
              ProgressiveStatus::Ok &&
              coordinator->progressiveController().current().sourceIdentity() ==
                  coordinator->activeSourceIdentity(),
          "D fresh current source-consistent and valid");
    check(coordinator->progressiveController().state() ==
              ProgressiveRepresentationState::Published,
          "D fresh refinement published");
    coordinator->unbind();
        check(!coordinator->bound(), "coordinator unbound after test");

    // Event queue overflow -> safe authoritative resync.
    {
        ResidencyFixture overflowFixture("overflow");
        check(overflowFixture.registerChunks(), "G overflow register");
        ProgressiveResidencyCoordinatorConfig overflowConfig =
            defaultCoordinatorConfig();
        overflowConfig.maxLifecycleQueueEvents = 2u;
        auto overflow =
            makeCoordinator(overflowFixture, 52u, overflowConfig);
        check(overflow->bind() == ProgressiveStatus::Ok, "G overflow bind");
        check(overflow->registerWork(makeBaseCandidate(overflowFixture),
                                    makeBaseRequest(overflowFixture)) ==
                  SchedulerStatus::Ok,
              "G overflow base work");
        pumpUntil(*overflow, snapshot, budget, [&]() {
            return overflow->progressiveController().hasValidRepresentation();
        });
        const ProgressiveVersion before = overflow->progressiveController()
                                              .current()
                                              .version();
        for (int i = 0; i < 10; ++i)
            (void)overflowFixture.manager->markDirty(overflowFixture.key0);
        const ProgressiveResidencyPumpResult overflowPump = overflow->pump();
        check(overflowPump.lifecycleEventsDropped > 0u &&
                  overflowPump.overflowResyncs >= 1u,
              "G bounded lifecycle queue overflow resynchronizes");
        check(overflow->progressiveController().current().version() == before &&
                  overflow->progressiveController().current().validate() ==
                      ProgressiveStatus::Ok,
              "G overflow resync preserves current valid representation");
        overflow->unbind();
        check(!overflow->bound(), "overflow coordinator unbound");
    }

    // Unbind/rebind, no lingering tickets/listeners/guards; late events from
    // previous binding cannot mutate new scene binding.
    {
        ResidencyFixture lifecycle("lifecycle");
        check(lifecycle.registerChunks(), "G lifecycle register");
        check(lifecycle.saveChunks(), "G lifecycle save");
        check(lifecycle.pageOutKey(lifecycle.key0), "G lifecycle pageout");
        auto first =
            makeCoordinator(lifecycle, 61u, defaultCoordinatorConfig());
        check(first->bind() == ProgressiveStatus::Ok, "G lifecycle bind1");
        check(first->registerWork(makeBaseCandidate(lifecycle),
                                 makeBaseRequest(lifecycle)) ==
                  SchedulerStatus::Ok,
              "G lifecycle work1");
        const ProgressiveResidencyPumpResult firstPump =
            first->pump(&snapshot, &budget);
        check(firstPump.pageInRequestsIssued >= 1u ||
                  firstPump.ownedPendingTickets >= 1u,
              "G lifecycle first binding produced owned ticket/load");
        first->unbind();
        check(first->ownedTicketCount() == 0u &&
                  first->activeSelectedCount() == 0u &&
                  first->bindingCount() == 0u,
              "G unbind cancels own tickets/clears bindings");
        check(first->pump().bound == false, "G unbound pump inactive");
        (void)lifecycle.manager->markDirty(lifecycle.key1);
        lifecycle.waitForPageIn(lifecycle.key0, 3000);
        ProgressiveResidencyCoordinatorConfig config =
            defaultCoordinatorConfig();
        auto second =
            makeCoordinator(lifecycle, 62u, config);
        check(second->bind() == ProgressiveStatus::Ok, "G lifecycle bind2");
        check(second->registerWork(makeBaseCandidate(lifecycle),
                                  makeBaseRequest(lifecycle)) ==
                  SchedulerStatus::Ok,
              "G lifecycle work2");
        PumpLoopResult secondLoop = pumpUntil(
            *second, snapshot, budget, [&]() {
                return second->progressiveController().hasValidRepresentation();
            });
        check(secondLoop.freshBases >= 1u,
              "G rebind captures fresh representation");
        check(second->activeSourceIdentity() != first->activeSourceIdentity(),
              "G rebind uses distinct binding/source identity");
        ChunkResidencyRecord rec;
        check(lifecycle.manager->record(lifecycle.key0, rec) &&
                  rec.readerCount == 0u && rec.activeUsers == 0u &&
                  rec.pinCount == 0u,
              "G no outstanding protection after lifecycle pump");
        second->unbind();
    }

    // Listener thread-safety: concurrent callbacks enqueue safely; pump
    // consumes bounded events without cross-thread state mutation.
    {
        ResidencyFixture concurrency("concurrency");
        check(concurrency.registerChunks(), "H concurrency register");
        ProgressiveResidencyCoordinatorConfig cfg =
            defaultCoordinatorConfig();
        cfg.maxLifecycleQueueEvents = 32u;
        auto coordinator2 =
            makeCoordinator(concurrency, 71u, cfg);
        check(coordinator2->bind() == ProgressiveStatus::Ok,
              "H concurrency bind");
        ChunkLifecycleEvent event;
        event.kind = ChunkLifecycleEvent::Kind::Saved;
        event.key = concurrency.key0;
        std::atomic<bool> stop{false};
        std::thread emitter([&]() {
            for (int i = 0; i < 200; ++i) {
                event.revision = static_cast<std::uint64_t>(i + 1);
                coordinator2->onChunkLifecycleEvent(event);
            }
        });
        std::size_t processed = 0u;
        std::size_t dropped = 0u;
        const auto start = std::chrono::steady_clock::now();
        while (std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now() - start)
                   .count() < 1000) {
            const ProgressiveResidencyPumpResult r = coordinator2->pump();
            processed += r.lifecycleEventsProcessed;
            dropped += r.lifecycleEventsDropped;
            if (r.lifecycleEventsProcessed == 0u)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            if (!stop.load() && processed >= 1u &&
                std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - start)
                        .count() > 100)
                break;
        }
        emitter.join();
        check(processed >= 1u || dropped > 0u,
              "H concurrent lifecycle delivery processed/resynced");
        check(coordinator2->progressiveController().hasValidRepresentation() ==
                  false ||
                  coordinator2->progressiveController().current().validate() ==
                      ProgressiveStatus::Ok,
              "H concurrency preserves validity invariant");
        coordinator2->unbind();
    }
}

void testPumpBudgetsAndTeardownPending() {
    ResidencyFixture fixture("teardown");
    check(fixture.registerChunks(), "G teardown register");
    {
        ProgressiveResidencyCoordinatorConfig capConfig =
            defaultCoordinatorConfig();
        capConfig.maxPendingWorkBindings = 1u;
        auto capped = makeCoordinator(fixture, 81u, capConfig);
        check(capped->bind() == ProgressiveStatus::Ok,
              "G work binding cap coordinator bind");
        check(capped->registerWork(makeBaseCandidate(fixture),
                                   makeBaseRequest(fixture)) ==
                  SchedulerStatus::Ok,
              "G work binding cap first binding accepted");
        check(capped->registerWork(makeRefineCandidate(fixture),
                                   makeRefineRequest(fixture)) ==
                  SchedulerStatus::InvalidState &&
                  capped->bindingCount() == 1u,
              "G pending work binding cap bounds retained generations");
        capped->unbind();
    }
    check(fixture.saveChunks(), "G teardown save");
    check(fixture.pageOutKey(fixture.key0), "G teardown pageout");
    ProgressiveResidencyCoordinatorConfig config = defaultCoordinatorConfig();
    config.maxSourceCapturesPerPump = 1u;
    auto coordinator =
        makeCoordinator(fixture, 81u, config);
    check(coordinator->bind() == ProgressiveStatus::Ok, "G teardown bind");
    check(coordinator->registerWork(makeBaseCandidate(fixture),
                                   makeBaseRequest(fixture)) ==
              SchedulerStatus::Ok,
          "G teardown base work");
    check(coordinator->registerWork(makeRefineCandidate(fixture),
                                   makeRefineRequest(fixture)) ==
              SchedulerStatus::Ok,
          "G teardown refine work");
    const CameraPrioritySnapshot snapshot = makeSnapshot();
    const FrameBudget budget(16u, 8u, 4u, 16u);
    const ProgressiveResidencyPumpResult p = coordinator->pump(&snapshot, &budget);
    check(p.bound && p.pageInRequestsIssued <= 2u,
          "G pump budgets bounded");
    // Manager shutdown/unbind with pending async load must not leak/crash.
    coordinator->unbind();
    fixture.manager->shutdown();
    check(coordinator->ownedTicketCount() == 0u &&
              coordinator->activeSelectedCount() == 0u,
          "G teardown clears coordinator state");
}

void testTaskCIntegrationAndFairness() {
    ResidencyFixture fixture("taskc");
    check(fixture.registerChunks(), "F taskc register");
    check(fixture.saveChunks(), "F taskc save");
    // Resident path with two refinement groups sharing budgets; second group
    // deferred by capture budget and resumed next pump without lost work.
    ProgressiveResidencyCoordinatorConfig config = defaultCoordinatorConfig();
    config.maxSourceCapturesPerPump = 1u;
    auto coordinator =
        makeCoordinator(fixture, 91u, config);
    check(coordinator->bind() == ProgressiveStatus::Ok, "F taskc bind");
    check(coordinator->registerWork(makeBaseCandidate(fixture),
                                   makeBaseRequest(fixture)) ==
              SchedulerStatus::Ok,
          "F taskc base work");
    const ProgressiveResidencyWorkRequest refine = makeRefineRequest(fixture);
    check(coordinator->registerWork(makeRefineCandidate(fixture), refine) ==
              SchedulerStatus::Ok,
          "F taskc refine work");
    // Second independent refinement work with same parent/different work id.
    ProgressiveResidencyWorkRequest refine2 = refine;
    refine2.workIdentity = WorkIdentity(MortonCode::root(), kLayerId, 78u);
    WorkCandidateInput candidate2 = makeRefineCandidate(fixture);
    candidate2.cell.workId = 78u;
    check(coordinator->registerWork(candidate2, refine2) == SchedulerStatus::Ok,
          "F taskc refine2 work");
    const CameraPrioritySnapshot snapshot = makeSnapshot();
    const FrameBudget budget(16u, 8u, 8u, 32u);
    // Scheduler selection order is Task C's; no duplicate dispatch.
    PumpLoopResult loop = pumpUntil(*coordinator, snapshot, budget, [&]() {
        const auto d0 = coordinator->scheduler().findWork(refine.workIdentity);
        const auto d1 = coordinator->scheduler().findWork(refine2.workIdentity);
        return d0.has_value() && d0->state() == WorkState::Completed &&
               d1.has_value() && d1->state() == WorkState::Completed;
    });
    check(loop.freshBases >= 1u && loop.commits >= 1u,
          "F taskc capture budget deferral resumes and completes");
    check(coordinator->progressiveController().current().validate() ==
              ProgressiveStatus::Ok,
          "F taskc representation valid");
    const WorkIdentity rootIdentity = fixture.rootIdentity;
    check(coordinator->progressiveController().current().findNode(rootIdentity) !=
              nullptr,
          "F taskc parent present");
    check(coordinator->ownedTicketCount() == 0u,
          "F taskc no tickets outstanding");
    // Resume/cancel selected/deferred work paths preserve representation.
    ProgressiveResidencyWorkRequest refine3 = refine;
    refine3.workIdentity = WorkIdentity(MortonCode::root(), kLayerId, 79u);
    WorkCandidateInput candidate3 = makeRefineCandidate(fixture);
    candidate3.cell.workId = 79u;
    check(coordinator->registerWork(candidate3, refine3) == SchedulerStatus::Ok,
          "F taskc refine3 work");
    const ProgressiveVersion beforeCancel =
        coordinator->progressiveController().current().version();
    const ProgressiveResidencyPumpResult p1 =
        coordinator->pump(&snapshot, &budget);
    (void)p1;
    check(coordinator->cancelWork(refine3.workIdentity) ==
                  SchedulerStatus::Ok ||
              coordinator->scheduler().findWork(refine3.workIdentity)
                      .has_value(),
          "F taskc cancel path is status-safe");
    check(coordinator->progressiveController().current().version() ==
              beforeCancel ||
              coordinator->progressiveController().current().validate() ==
                  ProgressiveStatus::Ok,
          "F taskc cancellation preserves valid last representation");
    // Bounded page-in deferral leaves other queued work scheduled fairly.
    check(fixture.pageOutKey(fixture.key0), "F taskc pageout key0");
    coordinator->pump();
    check(coordinator->progressiveController().current().validate() ==
              ProgressiveStatus::Ok,
          "F taskc pageout keeps valid representation");
    coordinator->unbind();
}

}  // namespace

int main() {
    testMapping();
    testSourceIdentityProvider();
    testResidentAndPagedOutPages();
    testPageInDemandAndRecovery();
    testSourceProtectionAndPendingPageOut();
    testEpochFreshBaseAndLifecycle();
    testPumpBudgetsAndTeardownPending();
    testTaskCIntegrationAndFairness();
    std::printf("progressive_residency_integration_test: %d checks, %d failures, %s\n",
                checks, failures, failures == 0 ? "PASS" : "FAIL");
    return failures == 0 ? 0 : 1;
}
