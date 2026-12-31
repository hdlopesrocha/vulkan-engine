// CPU-only benchmark for Phase 6B Task E residency-aware progressive
// orchestration: mapping/identity/event/guard micro costs plus resident,
// mixed paged-out, deferred resumption, epoch invalidation and failure-heavy
// coordinator workloads using the real Phase 5B manager/store/pager.
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "src/app/controllers/progressive/ProgressiveResidencyCoordinator.hpp"
#include "src/app/controllers/progressive/ProgressiveResidencyMapper.hpp"
#include "src/app/controllers/progressive/ProgressiveSourceIdentityProvider.hpp"
#include "src/geometry/octree/traversal/CameraPrioritySnapshot.hpp"
#include "src/geometry/octree/traversal/CameraPrioritySnapshotParameters.hpp"
#include "src/geometry/octree/traversal/CameraPriorityStatus.hpp"
#include "src/geometry/octree/traversal/CameraProjectionType.hpp"
#include "src/geometry/octree/traversal/FrameBudget.hpp"
#include "src/geometry/octree/residency/ChunkResidencyLease.hpp"
#include "tests/progressive_residency_test_support.hpp"

namespace {

using namespace progressive_residency_test_support;
using Clock = std::chrono::steady_clock;
volatile std::uint64_t gSink = 0u;

struct Stats {
    double medianNs = 0.0;
    double p95Ns = 0.0;
};

template <typename Fn>
Stats measure(int reps, Fn&& fn) {
    fn();
    std::vector<double> samples;
    samples.reserve(static_cast<std::size_t>(reps));
    for (int rep = 0; rep < reps; ++rep) {
        const auto start = Clock::now();
        fn();
        const auto end = Clock::now();
        samples.push_back(
            std::chrono::duration<double, std::nano>(end - start).count());
    }
    std::sort(samples.begin(), samples.end());
    Stats stats;
    stats.medianNs = samples[samples.size() / 2u];
    const std::size_t idx = std::min(
        samples.size() - 1u,
        static_cast<std::size_t>(std::ceil(0.95 * samples.size())) - 1u);
    stats.p95Ns = samples[idx];
    return stats;
}

CameraPrioritySnapshot makeSnapshot() {
    CameraPrioritySnapshotParameters params;
    params.snapshotId = 777u;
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
    (void)CameraPrioritySnapshot::tryCreate(params, snapshot, &status);
    return snapshot;
}

WorkCandidateInput makeCandidate(const WorkIdentity& identity,
                                 WorkClass workClass) {
    WorkCandidateInput candidate;
    candidate.cell.boundsMin = glm::vec3(0.0f);
    candidate.cell.boundsMax = glm::vec3(16.0f);
    candidate.cell.morton = identity.mortonCode();
    candidate.cell.layerId = identity.layerId();
    candidate.cell.workId = identity.workId();
    candidate.cell.currentEdgeLength = 16.0;
    candidate.cell.desiredEdgeLength = 8.0;
    candidate.cell.readiness = CellReadiness::CpuResident;
    candidate.cell.lodTargetScale = 1.0;
    candidate.workClass = workClass;
    candidate.estimatedCostUnits = 1u;
    candidate.expandable = true;
    return candidate;
}

ProgressiveResidencyWorkRequest baseRequest(const ResidencyFixture& fixture) {
    ProgressiveResidencyWorkRequest request;
    request.workIdentity = fixture.rootIdentity;
    request.parentIdentity = fixture.rootIdentity;
    request.requiredChunks = {fixture.key0, fixture.key1};
    request.baseCapture = true;
    return request;
}

ProgressiveResidencyWorkRequest refineRequest(
    const ResidencyFixture& fixture, std::uint64_t workId) {
    ProgressiveResidencyWorkRequest request;
    request.workIdentity = WorkIdentity(MortonCode::root(), kLayerId, workId);
    request.parentIdentity = fixture.rootIdentity;
    request.requiredChunks = {fixture.key0, fixture.key1};
    request.baseCapture = false;
    return request;
}

ProgressiveResidencyCoordinatorConfig baseConfig() {
    ProgressiveResidencyCoordinatorConfig config;
    config.maxPageInRequestsPerPump = 2u;
    config.maxPendingPageInTickets = 8u;
    config.maxSourceCapturesPerPump = 2u;
    config.maxLoadRetryAttempts = 1u;
    config.pollManagerCompletions = true;
    return config;
}

struct WorkloadResult {
    bool ok = false;
    double medianNs = 0.0;
    double p95Ns = 0.0;
    std::size_t pumps = 0u;
    std::size_t issued = 0u;
    std::size_t invalidations = 0u;
    std::size_t freshBases = 0u;
    std::size_t commits = 0u;
    std::size_t deferred = 0u;
};

WorkloadResult runResidentWorkload(const CameraPrioritySnapshot& snapshot,
                                   int reps) {
    WorkloadResult out;
    std::vector<double> samples;
    for (int rep = 0; rep < reps; ++rep) {
        ResidencyFixture fixture("bench-resident");
        if (!fixture.registerChunks()) break;
        ProgressiveResidencyCoordinator coordinator(
            *fixture.manager, static_cast<std::uint64_t>(101 + rep),
            [&fixture]() { return fixture.manager->diagnostics().pageInRequests; },
            baseConfig());
        (void)coordinator.bind();
        (void)coordinator.registerWork(makeCandidate(fixture.rootIdentity,
                                                     WorkClass::Root),
                                       baseRequest(fixture));
        ProgressiveResidencyWorkRequest r = refineRequest(fixture, 90u);
        (void)coordinator.registerWork(
            makeCandidate(r.workIdentity, WorkClass::Node), r);
        const FrameBudget budget(16u, 8u, 8u, 32u);
        const auto start = Clock::now();
        std::size_t pumps = 0u;
        while (pumps < 100u) {
            const ProgressiveResidencyPumpResult r2 =
                coordinator.pump(&snapshot, &budget);
            ++pumps;
            out.issued += r2.pageInRequestsIssued;
            out.invalidations += r2.sourceInvalidations;
            out.freshBases += r2.freshBasesInstalled;
            out.commits += r2.representationCommits;
            out.deferred += r2.workDeferred;
            if (coordinator.progressiveController()
                    .current()
                    .findChildGroup(fixture.rootIdentity) != nullptr)
                break;
            std::this_thread::sleep_for(std::chrono::microseconds(50));
        }
        const auto end = Clock::now();
        samples.push_back(
            std::chrono::duration<double, std::nano>(end - start).count());
        out.pumps = pumps;
        out.ok = coordinator.progressiveController().hasValidRepresentation();
        coordinator.unbind();
    }
    if (!samples.empty()) {
        std::sort(samples.begin(), samples.end());
        out.medianNs = samples[samples.size() / 2u];
        out.p95Ns = samples.back();
    }
    return out;
}

WorkloadResult runPagedOutWorkload(const CameraPrioritySnapshot& snapshot,
                                   int reps) {
    WorkloadResult out;
    std::vector<double> samples;
    for (int rep = 0; rep < reps; ++rep) {
        ResidencyFixture fixture("bench-pagedout");
        if (!fixture.registerChunks() || !fixture.saveChunks() ||
            !fixture.pageOutKey(fixture.key0))
            break;
        ProgressiveResidencyCoordinator coordinator(
            *fixture.manager, static_cast<std::uint64_t>(201 + rep),
            [&fixture]() { return fixture.manager->diagnostics().pageInRequests; },
            baseConfig());
        (void)coordinator.bind();
        (void)coordinator.registerWork(makeCandidate(fixture.rootIdentity,
                                                     WorkClass::Root),
                                       baseRequest(fixture));
        ProgressiveResidencyWorkRequest r = refineRequest(fixture, 91u);
        (void)coordinator.registerWork(
            makeCandidate(r.workIdentity, WorkClass::Node), r);
        const FrameBudget budget(16u, 8u, 8u, 32u);
        const auto start = Clock::now();
        std::size_t pumps = 0u;
        while (pumps < 200u) {
            const ProgressiveResidencyPumpResult r2 =
                coordinator.pump(&snapshot, &budget);
            ++pumps;
            out.issued += r2.pageInRequestsIssued;
            out.invalidations += r2.sourceInvalidations;
            out.freshBases += r2.freshBasesInstalled;
            out.commits += r2.representationCommits;
            out.deferred += r2.workDeferred;
            if (coordinator.progressiveController()
                    .current()
                    .findChildGroup(fixture.rootIdentity) != nullptr)
                break;
            std::this_thread::sleep_for(std::chrono::microseconds(100));
        }
        const auto end = Clock::now();
        samples.push_back(
            std::chrono::duration<double, std::nano>(end - start).count());
        out.pumps = pumps;
        out.ok = coordinator.progressiveController().hasValidRepresentation();
        coordinator.unbind();
    }
    if (!samples.empty()) {
        std::sort(samples.begin(), samples.end());
        out.medianNs = samples[samples.size() / 2u];
        out.p95Ns = samples.back();
    }
    return out;
}

WorkloadResult runDeferredResumptionWorkload(
    const CameraPrioritySnapshot& snapshot, int reps) {
    WorkloadResult out;
    std::vector<double> samples;
    for (int rep = 0; rep < reps; ++rep) {
        ResidencyFixture fixture("bench-deferred");
        if (!fixture.registerChunks()) break;
        ProgressiveResidencyCoordinatorConfig config = baseConfig();
        config.maxSourceCapturesPerPump = 1u;
        ProgressiveResidencyCoordinator coordinator(
            *fixture.manager, static_cast<std::uint64_t>(301 + rep),
            [&fixture]() { return fixture.manager->diagnostics().pageInRequests; },
            config);
        (void)coordinator.bind();
        (void)coordinator.registerWork(makeCandidate(fixture.rootIdentity,
                                                     WorkClass::Root),
                                       baseRequest(fixture));
        for (std::uint64_t id = 92u; id <= 94u; ++id) {
            ProgressiveResidencyWorkRequest r = refineRequest(fixture, id);
            (void)coordinator.registerWork(
                makeCandidate(r.workIdentity, WorkClass::Node), r);
        }
        const FrameBudget budget(16u, 8u, 8u, 32u);
        const auto start = Clock::now();
        std::size_t pumps = 0u;
        while (pumps < 100u) {
            const ProgressiveResidencyPumpResult r2 =
                coordinator.pump(&snapshot, &budget);
            ++pumps;
            out.freshBases += r2.freshBasesInstalled;
            out.commits += r2.representationCommits;
            out.deferred += r2.workDeferred;
            bool allDone = true;
            for (std::uint64_t id = 92u; id <= 94u; ++id) {
                const auto w = coordinator.scheduler().findWork(
                    WorkIdentity(MortonCode::root(), kLayerId, id));
                if (!w || w->state() != WorkState::Completed) allDone = false;
            }
            if (allDone) break;
        }
        const auto end = Clock::now();
        samples.push_back(
            std::chrono::duration<double, std::nano>(end - start).count());
        out.pumps = pumps;
        out.ok = coordinator.progressiveController().current().validate() ==
                 ProgressiveStatus::Ok;
        coordinator.unbind();
    }
    if (!samples.empty()) {
        std::sort(samples.begin(), samples.end());
        out.medianNs = samples[samples.size() / 2u];
        out.p95Ns = samples.back();
    }
    return out;
}

WorkloadResult runEpochInvalidationWorkload(int reps) {
    WorkloadResult out;
    std::vector<double> samples;
    for (int rep = 0; rep < reps; ++rep) {
        ResidencyFixture fixture("bench-invalidation");
        if (!fixture.registerChunks()) break;
        ProgressiveResidencyCoordinator coordinator(
            *fixture.manager, static_cast<std::uint64_t>(401 + rep),
            [&fixture]() { return fixture.manager->diagnostics().pageInRequests; },
            baseConfig());
        (void)coordinator.bind();
        (void)coordinator.registerWork(makeCandidate(fixture.rootIdentity,
                                                     WorkClass::Root),
                                       baseRequest(fixture));
        const auto start = Clock::now();
        const ProgressiveResidencyPumpResult p =
            coordinator.pump();
        (void)p;
        (void)fixture.manager->markDirty(fixture.key0);
        const ProgressiveResidencyPumpResult invalidated = coordinator.pump();
        const auto end = Clock::now();
        samples.push_back(
            std::chrono::duration<double, std::nano>(end - start).count());
        out.invalidations = invalidated.sourceInvalidations;
        out.ok = invalidated.sourceInvalidations >= 1u;
        out.pumps = 1u;
        coordinator.unbind();
    }
    if (!samples.empty()) {
        std::sort(samples.begin(), samples.end());
        out.medianNs = samples[samples.size() / 2u];
        out.p95Ns = samples.back();
    }
    return out;
}

WorkloadResult runFailureHeavyWorkload(const CameraPrioritySnapshot& snapshot,
                                       int reps) {
    WorkloadResult out;
    std::vector<double> samples;
    for (int rep = 0; rep < reps; ++rep) {
        ResidencyFixture fixture("bench-failure");
        if (!fixture.registerChunks() || !fixture.saveChunks() ||
            !fixture.pageOutKey(fixture.key0))
            break;
        std::error_code ec;
        std::filesystem::remove(fixture.store->chunkPath(fixture.key0), ec);
        ProgressiveResidencyCoordinatorConfig config = baseConfig();
        config.maxLoadRetryAttempts = 1u;
        ProgressiveResidencyCoordinator coordinator(
            *fixture.manager, static_cast<std::uint64_t>(501 + rep),
            [&fixture]() { return fixture.manager->diagnostics().pageInRequests; },
            config);
        (void)coordinator.bind();
        (void)coordinator.registerWork(makeCandidate(fixture.rootIdentity,
                                                     WorkClass::Root),
                                       baseRequest(fixture));
        const FrameBudget budget(16u, 8u, 4u, 16u);
        const auto start = Clock::now();
        std::size_t pumps = 0u;
        while (pumps < 200u) {
            const ProgressiveResidencyPumpResult r2 =
                coordinator.pump(&snapshot, &budget);
            ++pumps;
            out.issued += r2.pageInRequestsIssued;
            out.invalidations += r2.sourceInvalidations;
            out.deferred += r2.workDeferred;
            const auto diag =
                coordinator.workDiagnostic(fixture.rootIdentity);
            if (diag && diag->phase ==
                            ProgressiveResidencyWorkPhase::TerminalFailed)
                break;
            std::this_thread::sleep_for(std::chrono::microseconds(100));
        }
        const auto end = Clock::now();
        samples.push_back(
            std::chrono::duration<double, std::nano>(end - start).count());
        out.pumps = pumps;
        const auto diag = coordinator.workDiagnostic(fixture.rootIdentity);
        out.ok = diag && diag->phase ==
                            ProgressiveResidencyWorkPhase::TerminalFailed;
        coordinator.unbind();
    }
    if (!samples.empty()) {
        std::sort(samples.begin(), samples.end());
        out.medianNs = samples[samples.size() / 2u];
        out.p95Ns = samples.back();
    }
    return out;
}

}  // namespace

int main(int argc, char** argv) {
    std::string logDir = "logs/camera-prioritized-morton/task-e";
    if (argc > 1) logDir = argv[1];
    const CameraPrioritySnapshot snapshot = makeSnapshot();

    ResidencyFixture micro("bench-micro");
    (void)micro.registerChunks();
    const Stats mapping = measure(9, [&]() {
        std::uint64_t local = 0u;
        for (int i = 0; i < 2000; ++i) {
            const auto m = ProgressiveResidencyMapper::mapFromManager(
                *micro.manager, micro.key0);
            local += static_cast<std::uint64_t>(m.availability);
        }
        gSink ^= local;
    });
    std::vector<ProgressiveSourceComponent> comps1 = {
        {micro.key0, micro.tree->structureGeneration(), 1u}};
    std::vector<ProgressiveSourceComponent> comps4 = {
        {micro.key0, micro.tree->structureGeneration(), 1u},
        {micro.key1, micro.tree->structureGeneration(), 1u},
        {micro.key0, micro.tree->structureGeneration(), 2u},
        {micro.key1, micro.tree->structureGeneration(), 2u}};
    // Unique keys required for a valid identity benchmark.
    ChunkKey k2 = micro.key0; k2.gridX = 2;
    ChunkKey k3 = micro.key0; k3.gridX = 3;
    comps4 = {{micro.key0, 1u, 1u}, {micro.key1, 1u, 1u},
              {k2, 1u, 1u}, {k3, 1u, 1u}};
    const Stats identity1 = measure(9, [&]() {
        ProgressiveSourceIdentityRequest req;
        req.sceneBindingToken = 7u; req.contentEpoch = 3u;
        req.sourceSnapshotId = 5u; req.components = comps1;
        for (int i = 0; i < 2000; ++i) {
            const auto r = ProgressiveSourceIdentityProvider::build(req);
            gSink ^= r.identity.sourceRevision;
        }
    });
    const Stats identity4 = measure(9, [&]() {
        ProgressiveSourceIdentityRequest req;
        req.sceneBindingToken = 7u; req.contentEpoch = 3u;
        req.sourceSnapshotId = 5u; req.components = comps4;
        for (int i = 0; i < 2000; ++i) {
            const auto r = ProgressiveSourceIdentityProvider::build(req);
            gSink ^= r.identity.sourceRevision;
        }
    });
    const Stats guard = measure(9, [&]() {
        for (int i = 0; i < 1000; ++i) {
            ChunkResidencyLease lease;
            if (micro.manager->tryAcquireReaderGuard(micro.key0, lease))
                gSink ^= lease.valid() ? 1u : 0u;
            lease.reset();
        }
    });

    ProgressiveResidencyCoordinator eventCoordinator(
        *micro.manager, 601u, [&micro]() { return 1u; }, baseConfig());
    (void)eventCoordinator.bind();
    ChunkLifecycleEvent savedEvent;
    savedEvent.kind = ChunkLifecycleEvent::Kind::Saved;
    savedEvent.key = micro.key0;
    const Stats eventInsert = measure(9, [&]() {
        for (int i = 0; i < 5000; ++i)
            eventCoordinator.onChunkLifecycleEvent(savedEvent);
    });
    for (int i = 0; i < 100; ++i)
        eventCoordinator.onChunkLifecycleEvent(savedEvent);
    const Stats eventConsume = measure(9, [&]() {
        for (int i = 0; i < 60; ++i)
            eventCoordinator.onChunkLifecycleEvent(savedEvent);
        const auto r = eventCoordinator.pump();
        gSink ^= r.lifecycleEventsProcessed;
    });
    eventCoordinator.unbind();

    const WorkloadResult resident = runResidentWorkload(snapshot, 3);
    const WorkloadResult paged = runPagedOutWorkload(snapshot, 3);
    const WorkloadResult deferred = runDeferredResumptionWorkload(snapshot, 3);
    const WorkloadResult invalidation = runEpochInvalidationWorkload(3);
    const WorkloadResult failure = runFailureHeavyWorkload(snapshot, 3);

    const auto perOp = [](const Stats& s, double ops) {
        return s.medianNs / ops;
    };
    std::printf("Task E micro metrics (ns/op median): mapping=%.1f "
                "identity1=%.1f identity4=%.1f eventInsert=%.1f "
                "eventConsume=%.1f guardPair=%.1f\n",
                perOp(mapping, 2000.0), perOp(identity1, 2000.0),
                perOp(identity4, 2000.0), perOp(eventInsert, 5000.0),
                perOp(eventConsume, 60.0), perOp(guard, 1000.0));
    std::printf("Workloads (median us): resident=%.1f paged=%.1f "
                "deferred=%.1f invalidation=%.1f failure=%.1f\n",
                resident.medianNs / 1e3, paged.medianNs / 1e3,
                deferred.medianNs / 1e3, invalidation.medianNs / 1e3,
                failure.medianNs / 1e3);

    std::ofstream out(logDir +
                      "/progressive_residency_integration_benchmark.json");
    out << std::setprecision(10);
    out << "{\n  \"metadata\": {\"task\": \"phase6b_task_e_progressive_residency\", "
           "\"methodology\": \"median/p95 wall-clock; warm-up per metric; "
           "rates divide total by internal loop count\"},\n";
    out << "  \"micro_ns_per_op_median\": {\n"
        << "    \"residency_mapping_lookup\": " << perOp(mapping, 2000.0)
        << ",\n    \"source_identity_1_chunk\": " << perOp(identity1, 2000.0)
        << ",\n    \"source_identity_4_chunks\": " << perOp(identity4, 2000.0)
        << ",\n    \"event_queue_insert\": " << perOp(eventInsert, 5000.0)
        << ",\n    \"event_queue_consume\": " << perOp(eventConsume, 60.0)
        << ",\n    \"reader_guard_acquire_release\": " << perOp(guard, 1000.0)
        << "\n  },\n";
    const auto writeWorkload = [&](const char* name,
                                   const WorkloadResult& w, bool comma) {
        out << "    \"" << name << "\": {\"ok\": " << (w.ok ? "true" : "false")
            << ", \"median_ns\": " << w.medianNs
            << ", \"p95_ns\": " << w.p95Ns << ", \"pumps\": " << w.pumps
            << ", \"page_in_issued\": " << w.issued
            << ", \"source_invalidations\": " << w.invalidations
            << ", \"fresh_bases\": " << w.freshBases
            << ", \"commits\": " << w.commits
            << ", \"deferred_work\": " << w.deferred << "}"
            << (comma ? ",\n" : "\n");
    };
    out << "  \"workloads\": {\n";
    writeWorkload("resident_only", resident, true);
    writeWorkload("mixed_paged_out", paged, true);
    writeWorkload("deferred_resumption", deferred, true);
    writeWorkload("epoch_invalidation", invalidation, true);
    writeWorkload("failure_heavy", failure, false);
    out << "  }\n}\n";
    std::printf("json=%s\n",
                (logDir +
                 "/progressive_residency_integration_benchmark.json").c_str());
    return 0;
}
