// CPU-only Task F benchmark: deterministic upload planner, CPU mirror
// reconstruction, staging/scheduling budgets, publication latency and bounded
// retirement. Explicitly CPU/planner timings only; no GPU transfer timing is
// claimed by this program.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <memory>
#include <string>
#include <vector>

#include "src/geometry/octree/raymarch/progressive/ProgressiveTableBuilder.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuAbi.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuStreamingCoordinator.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuTableMirror.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuUploadPlanBuilder.hpp"
#include "tests/progressive_gpu_streaming_test_support.hpp"

namespace {

using namespace progressive_gpu_streaming_test_support;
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
    for (int i = 0; i < reps; ++i) {
        const auto start = Clock::now();
        fn();
        const auto end = Clock::now();
        samples.push_back(
            std::chrono::duration<double, std::nano>(end - start).count());
    }
    std::sort(samples.begin(), samples.end());
    Stats s;
    s.medianNs = samples[samples.size() / 2u];
    const auto idx = static_cast<std::size_t>(
        std::ceil(0.95 * static_cast<double>(samples.size()))) - 1u;
    s.p95Ns = samples[std::min(idx, samples.size() - 1u)];
    return s;
}

OctreeRaymarchTable makeSyntheticTable(std::size_t nodeCount,
                                      std::size_t rootCount) {
    OctreeRaymarchTable table;
    table.nodes.resize(nodeCount);
    table.layerRoots.resize(rootCount);
    table.layerProceduralBrushes.resize(rootCount);
    table.layerBrushIndices.resize(rootCount);
    for (std::size_t i = 0; i < nodeCount; ++i) {
        OctreeRaymarchNode& node = table.nodes[i];
        node.sdf0 = glm::vec4(static_cast<float>(i) * 0.001f, 1.0f, 2.0f,
                              3.0f);
        node.sdf1 = glm::vec4(4.0f, 5.0f, 6.0f, 7.0f);
        node.cubeMinSize = glm::vec4(static_cast<float>(i % 32u), 0.0f, 0.0f,
                                     8.0f);
        node.meta = glm::ivec4(static_cast<int>(i % 7u), 0, 3, 0);
        node.hsv0 = glm::vec4(0.1f, 0.2f, 0.3f, 4.0f);
        node.hsv1 = glm::vec4(1.0f, 1.0f, 0.5f, 0.0f);
    }
    for (std::size_t r = 0; r < rootCount; ++r) {
        table.layerRoots[r].nodeIndex =
            static_cast<std::uint32_t>(r % nodeCount);
        table.layerRoots[r].layerId = static_cast<std::int32_t>(r);
        table.layerRoots[r].kind = r % 2u;
        table.layerRoots[r].surfaceMin = glm::vec4(0.0f);
        table.layerRoots[r].surfaceMax = glm::vec4(8.0f, 8.0f, 8.0f, 0.0f);
    }
    table.rebuildActiveProceduralBrushes();
    table.version = 1u;
    return table;
}


}  // namespace

int main(int argc, char** argv) {
    std::string logDir = "logs/camera-prioritized-morton/task-f";
    if (argc > 1) logDir = argv[1];

    // Actual Task D fixture node sets/tables for table-build + scheduler runs.
    auto fixtures = makeFixtureTrees();
    const ProgressiveSourceIdentity source = sourceFor(101u, 1u, 1u, 1u);
    ProgressiveNodeSet roots;
    (void)captureRoots(fixtures, source, roots);
    ProgressiveNodeSet expanded = roots;
    (void)expandOneParent(fixtures, source, fixtures.back()->rootIdentity,
                          expanded);
    ProgressiveNodeSet deep = expanded;
    (void)expandOneParent(
        fixtures, source,
        childIdentitiesFor(fixtures.back()->rootIdentity)[4], deep);
    ProgressiveGpuStreamingConfig small = smallConfig();
    small.maxUploadBytesPerPump = 768ull * 1024ull * 1024ull;
    small.maxStagingBytes = 1024ull * 1024ull * 1024ull;
    small.maxStagingBlocks = 4096u;
    small.maxUploadOpsPerPump = 512u;
    small.maxOutstandingBatches = 8u;
    small.maxIncrementalRanges = 256u;

    OctreeRaymarchTable rootTable;
    OctreeRaymarchTable expandedTable;
    OctreeRaymarchTable deepTable;
    (void)buildTable(roots, small, rootTable);
    (void)buildTable(expanded, small, expandedTable);
    (void)buildTable(deep, small, deepTable);

    const Stats buildRoot = measure(31, [&]() {
        OctreeRaymarchTable t;
        (void)ProgressiveTableBuilder::build(roots, small.maxNodes,
                                             small.maxRoots, t);
        gSink ^= t.version;
    });
    const Stats buildExpanded = measure(31, [&]() {
        OctreeRaymarchTable t;
        (void)ProgressiveTableBuilder::build(expanded, small.maxNodes,
                                             small.maxRoots, t);
        gSink ^= t.version;
    });
    const Stats buildDeep = measure(31, [&]() {
        OctreeRaymarchTable t;
        (void)ProgressiveTableBuilder::build(deep, small.maxNodes,
                                             small.maxRoots, t);
        gSink ^= t.version;
    });

    struct PlanMetric {
        std::string name;
        std::size_t nodes = 0;
        bool full = false;
        std::uint32_t nodeRanges = 0;
        std::uint32_t rootRanges = 0;
        std::uint64_t changedBytes = 0;
        std::uint64_t avoidedBytes = 0;
        std::uint64_t totalBytes = 0;
        Stats time;
    };
    std::vector<PlanMetric> plans;

    auto measurePlan = [&](const std::string& name,
                           const OctreeRaymarchTable& base,
                           const OctreeRaymarchTable& target,
                           const ProgressiveGpuStreamingConfig& cfg,
                           bool fullInitial = false) {
        PlanMetric metric;
        metric.name = name;
        metric.nodes = std::max(base.nodes.size(), target.nodes.size());
        ProgressiveGpuUploadPlan plan;
        metric.time = measure(25, [&]() {
            ProgressiveGpuUploadPlan p;
            const ProgressiveVersion version{1u, 2u};
            (void)ProgressiveGpuUploadPlanBuilder::build(
                fullInitial ? nullptr : &base, nullptr, target, version,
                sourceFor(102u, 1u, 2u, 2u), cfg, false, p);
            gSink ^= p.changedBytes ^ p.avoidedBytes;
        });
        const ProgressiveVersion version{1u, 2u};
        (void)ProgressiveGpuUploadPlanBuilder::build(
            fullInitial ? nullptr : &base, nullptr, target, version,
            sourceFor(102u, 1u, 2u, 2u), cfg, false, plan);
        metric.full = plan.fullReplacement;
        metric.nodeRanges = plan.nodeRangeCount;
        metric.rootRanges = plan.rootRangeCount;
        metric.changedBytes = plan.changedBytes;
        metric.avoidedBytes = plan.avoidedBytes;
        metric.totalBytes = plan.totalTargetBytes();
        plans.push_back(metric);
    };

    small.maxNodes = 65536u;
    small.maxRoots = 8u;
    const char* sizes[3] = {"small", "medium", "large"};
    const std::size_t nodeCounts[3] = {256u, 2048u, 16384u};
    for (int s = 0; s < 3; ++s) {
        OctreeRaymarchTable base = makeSyntheticTable(nodeCounts[s], 4u);
        OctreeRaymarchTable fresh = base;
        ProgressiveGpuStreamingConfig fullCfg = small;
        measurePlan(std::string(sizes[s]) + "_full", base, fresh, fullCfg,
                    true);
        OctreeRaymarchTable single = base;
        mutateNodeSdf(single, nodeCounts[s] / 2u, 123.0f);
        measurePlan(std::string(sizes[s]) + "_incremental_one", base, single,
                    small);
        OctreeRaymarchTable sparse = base;
        mutateNodeSdf(sparse, 0u, 9.0f);
        mutateNodeSdf(sparse, 2u, 10.0f);
        ProgressiveGpuStreamingConfig sparseCfg = small;
        sparseCfg.coalesceGapBytes = 0u;
        sparseCfg.fullReplacementByteFraction = 1.0;
        measurePlan(std::string(sizes[s]) + "_incremental_sparse", base,
                    sparse, sparseCfg);
        ProgressiveGpuStreamingConfig coalesceCfg = sparseCfg;
        coalesceCfg.coalesceGapBytes = 4096u;
        measurePlan(std::string(sizes[s]) + "_coalesced", base, sparse,
                    coalesceCfg);
    }
    // Fresh base replacement and actual fixture refinement BFS-shift plan.
    Stats freshBaseTime = measure(25, [&]() {
        ProgressiveGpuUploadPlan p;
        const ProgressiveVersion version{2u, 3u};
        (void)ProgressiveGpuUploadPlanBuilder::build(
            &expandedTable, nullptr, expandedTable, version,
            sourceFor(102u, 1u, 2u, 2u), small, true, p);
        gSink ^= p.changedBytes;
    });
    PlanMetric freshMetric;
    freshMetric.name = "fixture_fresh_base";
    freshMetric.nodes = expandedTable.nodes.size();
    freshMetric.time = freshBaseTime;
    freshMetric.full = true;
    freshMetric.changedBytes = expandedTable.nodes.size() *
                                   sizeof(OctreeRaymarchNode) +
                               expandedTable.layerRoots.size() *
                                   sizeof(OctreeRaymarchRoot);
    freshMetric.totalBytes = freshMetric.changedBytes;
    plans.push_back(freshMetric);
    measurePlan("fixture_expanded_to_deep", expandedTable, deepTable, small);

    // CPU mirror reconstruction timings (full and incremental).
    ProgressiveGpuUploadPlan actualIncremental;
    (void)ProgressiveGpuUploadPlanBuilder::build(
        &expandedTable, nullptr, deepTable, ProgressiveVersion{2u, 3u},
        sourceFor(102u, 1u, 2u, 2u), small, false, actualIncremental);
    ProgressiveGpuUploadPlan fullActual;
    (void)ProgressiveGpuUploadPlanBuilder::build(
        nullptr, nullptr, expandedTable, ProgressiveVersion{2u, 3u},
        sourceFor(102u, 1u, 2u, 2u), small, false, fullActual);
    const Stats mirrorFullActual = measure(25, [&]() {
        ProgressiveGpuTableMirror mirror;
        (void)mirror.initialize(nullptr, fullActual, expandedTable);
        (void)mirror.applyOperations(fullActual.operations);
        gSink ^= mirror.nodeCount() + mirror.rootCount();
    });
    const Stats mirrorIncremental = measure(25, [&]() {
        ProgressiveGpuTableMirror mirror;
        if (mirror.initialize(&expandedTable, actualIncremental, deepTable)) {
            (void)mirror.applyOperations(actualIncremental.operations);
            gSink ^= mirror.exactMatches(deepTable) ? 1u : 0u;
        }
    });

    // Coordinator scheduling / publication / rapid supersession.
    auto cyclePublish = [&](const ProgressiveNodeSet& set, bool fresh) {
        ProgressiveGpuStreamingCoordinator coordinator(small);
        coordinator.submitNodeSet(set, source, 1u, fresh);
        ProgressiveGpuStreamingResult p;
        coordinator.pump(&p);
        for (std::uint64_t id : p.submittedBatchIds)
            coordinator.completeUpload(id, true, 1u);
        if (coordinator.pendingReadyToPublish()) coordinator.publishReady();
        gSink ^= coordinator.publicationSequence();
    };
    const Stats publishBase = measure(25, [&]() { cyclePublish(roots, false); });
    const Stats publishFreshDeep =
        measure(25, [&]() { cyclePublish(deep, true); });

    // Deferred resumption under tiny per-pump budget.
    ProgressiveGpuStreamingConfig tight = small;
    tight.maxUploadOpsPerPump = 1u;
    tight.maxUploadBytesPerPump =
        std::max(expandedTable.nodes.size() * sizeof(OctreeRaymarchNode),
                 expandedTable.layerRoots.size() * sizeof(OctreeRaymarchRoot));
    tight.maxOutstandingBatches = 1u;
    const Stats deferredCycle = measure(15, [&]() {
        ProgressiveGpuStreamingCoordinator coordinator(tight);
        coordinator.submitNodeSet(roots, source, 1u, false);
        for (int guard = 0; guard < 64 && coordinator.hasPending(); ++guard) {
            ProgressiveGpuStreamingResult p;
            if (coordinator.pump(&p) == ProgressiveGpuStreamingStatus::Ok) {
                for (std::uint64_t id : p.submittedBatchIds)
                    coordinator.completeUpload(id, true, 2u);
            }
            if (coordinator.pendingReadyToPublish())
                coordinator.publishReady();
        }
        gSink ^= coordinator.publicationSequence();
    });

    // Rapid superseding submissions: only latest pending retained bounded.
    const Stats supersedeCycle = measure(20, [&]() {
        ProgressiveGpuStreamingCoordinator coordinator(small);
        for (int i = 0; i < 8; ++i) {
            const ProgressiveNodeSet& set = (i % 2 == 0) ? roots : expanded;
            coordinator.submitNodeSet(set, source, 1u, true);
        }
        gSink ^= coordinator.stagingBytesUsed();
        coordinator.cancelPending();
    });

    // Retired lifetime with active frame slots.
    const Stats retirementCycle = measure(20, [&]() {
        ProgressiveGpuStreamingCoordinator coordinator(small);
        coordinator.submitNodeSet(roots, source, 1u, false);
        ProgressiveGpuStreamingResult p;
        coordinator.pump(&p);
        for (std::uint64_t id : p.submittedBatchIds)
            coordinator.completeUpload(id, true, 3u);
        coordinator.publishReady();
        coordinator.bindFrameSlot(0u, 500u);
        coordinator.submitNodeSet(expanded, source, 1u, false);
        coordinator.pump(&p);
        for (std::uint64_t id : p.submittedBatchIds)
            coordinator.completeUpload(id, true, 4u);
        coordinator.publishReady();
        coordinator.completeFrameUse(500u);
        coordinator.releaseFrameSlot(0u);
        gSink ^= coordinator.retiredRepresentationCount();
    });

    // Memory accounting per representation (host bytes modeled).
    const std::uint64_t expandedBytes =
        expandedTable.nodes.size() * sizeof(OctreeRaymarchNode) +
        expandedTable.layerRoots.size() * sizeof(OctreeRaymarchRoot);

    std::ofstream out(logDir + "/progressive_gpu_streaming_benchmark.json");
    out << std::setprecision(10);
    out << "{\n  \"metadata\": {"
           "\"task\": \"phase6b_task_f_progressive_gpu_streaming\", "
           "\"kind\": \"cpu_planner_only_no_gpu_transfer_timing\", "
           "\"methodology\": \"median/p95 wall-clock; warm-up per metric; "
           "planner/mirror/scheduler CPU only\"},\n";
    out << "  \"table_build_ns\": {\"fixture_roots\": " << buildRoot.medianNs
        << ", \"fixture_expanded\": " << buildExpanded.medianNs
        << ", \"fixture_deep\": " << buildDeep.medianNs << "},\n";
    out << "  \"planner\": [\n";
    for (std::size_t i = 0; i < plans.size(); ++i) {
        const PlanMetric& m = plans[i];
        out << "    {\"name\": \"" << m.name << "\", \"nodes\": " << m.nodes
            << ", \"full\": " << (m.full ? "true" : "false")
            << ", \"node_ranges\": " << m.nodeRanges
            << ", \"root_ranges\": " << m.rootRanges
            << ", \"changed_bytes\": " << m.changedBytes
            << ", \"avoided_bytes\": " << m.avoidedBytes
            << ", \"total_bytes\": " << m.totalBytes
            << ", \"median_ns\": " << m.time.medianNs
            << ", \"p95_ns\": " << m.time.p95Ns << "}"
            << (i + 1u == plans.size() ? "\n" : ",\n");
    }
    out << "  ],\n";
    out << "  \"mirror_ns\": {\"full_reconstruct_median\": "
        << mirrorFullActual.medianNs << ", \"full_reconstruct_p95\": "
        << mirrorFullActual.p95Ns
        << ", \"incremental_reconstruct_median\": " << mirrorIncremental.medianNs
        << ", \"incremental_reconstruct_p95\": " << mirrorIncremental.p95Ns
        << "},\n";
    out << "  \"scheduler_ns\": {\"publish_initial_median\": "
        << publishBase.medianNs << ", \"publish_fresh_deep_median\": "
        << publishFreshDeep.medianNs << ", \"deferred_resumption_median\": "
        << deferredCycle.medianNs << ", \"rapid_supersede_median\": "
        << supersedeCycle.medianNs << ", \"retirement_cycle_median\": "
        << retirementCycle.medianNs << "},\n";
    out << "  \"fixture\": {\"expanded_nodes\": " << expandedTable.nodes.size()
        << ", \"expanded_roots\": " << expandedTable.layerRoots.size()
        << ", \"expanded_table_bytes\": " << expandedBytes
        << ", \"deep_nodes\": " << deepTable.nodes.size()
        << ", \"incremental_changed_bytes\": "
        << actualIncremental.changedBytes
        << ", \"incremental_avoided_bytes\": "
        << actualIncremental.avoidedBytes
        << ", \"incremental_full_fallback\": "
        << (actualIncremental.fullReplacement ? "true" : "false") << "}\n}\n";

    std::printf("Task F CPU benchmark (planner/mirror/scheduler only; no GPU transfer timings)\n");
    std::printf("table build median ns: roots=%.0f expanded=%.0f deep=%.0f\n",
                buildRoot.medianNs, buildExpanded.medianNs, buildDeep.medianNs);
    for (const PlanMetric& m : plans) {
        std::printf("plan %-30s nodes=%zu full=%d ranges=%u+%u changed=%llu avoided=%llu median_ns=%.0f p95=%.0f\n",
                    m.name.c_str(), m.nodes, m.full ? 1 : 0, m.nodeRanges,
                    m.rootRanges,
                    static_cast<unsigned long long>(m.changedBytes),
                    static_cast<unsigned long long>(m.avoidedBytes),
                    m.time.medianNs, m.time.p95Ns);
    }
    std::printf("mirror median ns: full=%.0f incremental=%.0f\n",
                mirrorFullActual.medianNs, mirrorIncremental.medianNs);
    std::printf("scheduler median ns: publish=%.0f fresh=%.0f deferred=%.0f supersede=%.0f retire=%.0f\n",
                publishBase.medianNs, publishFreshDeep.medianNs,
                deferredCycle.medianNs, supersedeCycle.medianNs,
                retirementCycle.medianNs);
    std::printf("json=%s\n",
                (logDir + "/progressive_gpu_streaming_benchmark.json").c_str());
    return 0;
}
