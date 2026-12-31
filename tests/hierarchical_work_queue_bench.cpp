// CPU-only benchmark for Phase 6B Task C hierarchical work scheduler.
// Deterministic value inputs; wall-clock median timings for insertion,
// evaluation, hierarchical queues, extraction, expansion, full frames,
// fairness refresh, hysteresis and resumption. Includes a benchmark-only
// full-global-sort reference that is never production scheduling code.
// No Vulkan/GPU/runtime dependencies.
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#if defined(__GLIBC__)
#include <malloc.h>
#endif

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
#include "src/geometry/octree/traversal/HierarchicalWorkScheduler.hpp"
#include "src/geometry/octree/traversal/SchedulerConfig.hpp"
#include "src/geometry/octree/traversal/SchedulerStatus.hpp"
#include "src/geometry/octree/traversal/WorkCandidateInput.hpp"
#include "src/geometry/octree/traversal/WorkClass.hpp"
#include "src/geometry/octree/traversal/WorkIdentity.hpp"
#include "src/geometry/octree/traversal/WorkItem.hpp"

namespace {

using Clock = std::chrono::steady_clock;
volatile std::uint64_t gSink = 0u;

std::uint64_t rngState = 0x9e3779b97f4a7c15ull;

std::uint64_t nextRandom() {
    rngState ^= rngState << 7;
    rngState ^= rngState >> 9;
    rngState ^= rngState << 8;
    return rngState;
}

double randomUnit() {
    return static_cast<double>(nextRandom() & 0xFFFFFFFFull) /
           static_cast<double>(0xFFFFFFFFull);
}

double randomRange(double lo, double hi) {
    return lo + (hi - lo) * randomUnit();
}

CameraPrioritySnapshot makeSnapshot() {
    CameraPrioritySnapshotParameters params;
    params.snapshotId = 4242u;
    params.position = glm::vec3(0.0f, 0.0f, 0.0f);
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
    if (!ok || status != CameraPriorityStatus::Ok) {
        std::fprintf(stderr, "benchmark snapshot creation failed: %s\n",
                     cameraPriorityStatusName(status));
        std::exit(1);
    }
    return snapshot;
}

SchedulerConfig baseConfig() {
    SchedulerConfig config;
    config.fairnessBucketPerDeferredFrame = 1u;
    config.fairnessBucketCap = 1000000u;
    config.fairnessQuotaPeriodFrames = 0u;
    config.fairnessQuotaMinDeferredFrames = 1u;
    config.hysteresisRetentionFrames = 0u;
    return config;
}

std::vector<WorkCandidateInput> generateCandidates(std::size_t count) {
    rngState = 0x123456789abcdef0ull;
    std::vector<WorkCandidateInput> result;
    result.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        WorkCandidateInput input;
        const std::uint64_t index = static_cast<std::uint64_t>(i);
        MortonCode code = MortonCode::root();
        std::uint64_t remaining = index;
        for (int level = 0; level < 4; ++level) {
            const std::uint8_t octant =
                static_cast<std::uint8_t>(remaining & 7ull);
            remaining >>= 3;
            MortonCode child;
            if (!code.tryChild(octant, child)) break;
            code = child;
        }
        input.cell.morton = code;
        input.cell.layerId = static_cast<std::uint32_t>(index % 3u);
        input.cell.workId = 1000u + index;
        const double x = randomRange(-18.0, 18.0);
        const double y = randomRange(-10.0, 10.0);
        const double z = randomRange(-60.0, 8.0);
        const double half = randomRange(0.2, 2.5);
        input.cell.boundsMin =
            glm::vec3(static_cast<float>(x - half),
                      static_cast<float>(y - half),
                      static_cast<float>(z - half));
        input.cell.boundsMax =
            glm::vec3(static_cast<float>(x + half),
                      static_cast<float>(y + half),
                      static_cast<float>(z + half));
        input.cell.currentEdgeLength = randomRange(0.5, 4.0);
        input.cell.desiredEdgeLength = randomRange(0.25, 2.0);
        input.cell.readiness = static_cast<CellReadiness>(index % 8u);
        input.cell.lodTargetScale = 1.0;
        input.cell.fairnessAgeBucket = 0u;
        input.hasParent = false;
        input.workClass =
            index == 0u ? WorkClass::Root : WorkClass::Node;
        input.estimatedCostUnits =
            static_cast<std::uint32_t>(1u + (index % 3u));
        input.expandable = (index % 8u) == 0u;
        result.push_back(input);
    }
    return result;
}

double medianSeconds(std::vector<double> samples) {
    if (samples.empty()) return 0.0;
    std::sort(samples.begin(), samples.end());
    return samples[samples.size() / 2u];
}

template <typename Fn>
double measure(int reps, Fn&& fn) {
    fn();  // warm-up
    std::vector<double> samples;
    samples.reserve(static_cast<std::size_t>(reps));
    for (int rep = 0; rep < reps; ++rep) {
        const auto start = Clock::now();
        fn();
        const auto end = Clock::now();
        samples.push_back(
            std::chrono::duration<double>(end - start).count());
    }
    return medianSeconds(std::move(samples));
}

// Runs untimed setup for every repetition and times only the operation on the
// prepared state. Setup returns an owning state object (for example
// std::unique_ptr<HierarchicalWorkScheduler>).
template <typename SetupFn, typename TimedFn>
double measureWithSetup(int reps, SetupFn&& setup, TimedFn&& timed) {
    {
        auto warmState = setup();
        timed(warmState);
    }
    std::vector<double> samples;
    samples.reserve(static_cast<std::size_t>(reps));
    for (int rep = 0; rep < reps; ++rep) {
        auto state = setup();
        const auto start = Clock::now();
        timed(state);
        const auto end = Clock::now();
        samples.push_back(
            std::chrono::duration<double>(end - start).count());
    }
    return medianSeconds(std::move(samples));
}

std::unique_ptr<HierarchicalWorkScheduler> makePendingScheduler(
    const SchedulerConfig& config,
    const std::vector<WorkCandidateInput>& inputs) {
    auto scheduler = std::make_unique<HierarchicalWorkScheduler>(config);
    for (const WorkCandidateInput& input : inputs) {
        const SchedulerStatus status = scheduler->insertCandidate(input);
        if (status != SchedulerStatus::Ok) {
            std::fprintf(stderr, "benchmark insert failed: %s\n",
                         schedulerStatusName(status));
            std::exit(1);
        }
    }
    return scheduler;
}

std::unique_ptr<HierarchicalWorkScheduler> makeQueuedScheduler(
    const SchedulerConfig& config,
    const std::vector<WorkCandidateInput>& inputs,
    const CameraPrioritySnapshot& snapshot) {
    auto scheduler = makePendingScheduler(config, inputs);
    const FrameScheduleResult result = scheduler->beginFrame(
        snapshot, FrameBudget(FrameBudget::kUnlimited, 0u, 0u, 0u));
    if (result.status() != SchedulerStatus::Ok) {
        std::fprintf(stderr, "benchmark queue preparation failed: %s\n",
                     schedulerStatusName(result.status()));
        std::exit(1);
    }
    gSink ^= result.deferredItems();
    return scheduler;
}

struct SizeMetrics {
    std::size_t count = 0;
    double candidateInsertNsPerItem = 0.0;
    double directEvaluationNsPerItem = 0.0;
    double schedulerEvalQueueInsertNsPerItem = 0.0;
    double queueInsertionEstimateNsPerItem = 0.0;
    double hierarchicalExtractionAllNsPerItem = 0.0;
    double globalSortReferenceAllNsPerItem = 0.0;
    double frontierExpansionNsPerItem = 0.0;
    double fullFrameSelect16Ns = 0.0;
    double globalSortReferenceSelect16Ns = 0.0;
    double boundedFrameNs = 0.0;
    double fairnessRefreshNsPerItem = 0.0;
    double hysteresisSelectionNsPerSelection = 0.0;
    double hysteresisDisabledSelectionNsPerSelection = 0.0;
    double resumptionNsPerItem = 0.0;
    double approximateHeapBytesPerItem = 0.0;
};

SizeMetrics benchmarkSize(std::size_t count, int reps,
                          const CameraPrioritySnapshot& snapshot) {
    const std::vector<WorkCandidateInput> inputs =
        generateCandidates(count);
    CameraPriorityEvaluator evaluator(snapshot);
    SizeMetrics metrics;
    metrics.count = count;
    const SchedulerConfig config = baseConfig();
    const double countDouble = static_cast<double>(count);

    // 1. Candidate registration (pending work only).
    metrics.candidateInsertNsPerItem =
        measure(reps, [&]() {
            HierarchicalWorkScheduler scheduler(config);
            for (const WorkCandidateInput& input : inputs) {
                const SchedulerStatus status =
                    scheduler.insertCandidate(input);
                if (status != SchedulerStatus::Ok)
                    gSink ^= static_cast<std::uint64_t>(status);
            }
            gSink ^= scheduler.workCount();
        }) /
        countDouble * 1.0e9;

    // 2. Direct Task B priority evaluation baseline.
    auto evaluationOutput =
        std::make_unique<std::vector<CellPriority>>(count);
    metrics.directEvaluationNsPerItem =
        measure(reps, [&]() {
            std::uint64_t localSink = 0u;
            for (std::size_t i = 0; i < count; ++i) {
                (*evaluationOutput)[i] = evaluator.evaluate(inputs[i].cell);
                localSink ^= (*evaluationOutput)[i].workId();
            }
            gSink ^= localSink;
        }) /
        countDouble * 1.0e9;

    // 3. Scheduled evaluation stage: Task B evaluate + hierarchical queue
    // insertion on already registered pending work.
    metrics.schedulerEvalQueueInsertNsPerItem =
        measureWithSetup(
            reps,
            [&]() { return makePendingScheduler(config, inputs); },
            [&](auto& scheduler) {
                const FrameScheduleResult result = scheduler->beginFrame(
                    snapshot,
                    FrameBudget(FrameBudget::kUnlimited, 0u, 0u, 0u));
                gSink ^= result.candidatesEvaluated() +
                         result.deferredItems();
            }) /
        countDouble * 1.0e9;
    metrics.queueInsertionEstimateNsPerItem =
        std::max(0.0, metrics.schedulerEvalQueueInsertNsPerItem -
                          metrics.directEvaluationNsPerItem);

    // 4. Hierarchical queue extraction of all queued items in Task B order.
    metrics.hierarchicalExtractionAllNsPerItem =
        measureWithSetup(
            reps,
            [&]() { return makeQueuedScheduler(config, inputs, snapshot); },
            [&](auto& scheduler) {
                const FrameScheduleResult result = scheduler->beginFrame(
                    snapshot,
                    FrameBudget(0u, 0u, FrameBudget::kUnlimited,
                                FrameBudget::kUnlimited));
                gSink ^= result.selectedItemCount() + result.deferredItems();
            }) /
        countDouble * 1.0e9;

    // 5. Benchmark-only reference: global std::sort of all evaluated Task B
    // priorities (copy prepared in untimed setup, sort timed).
    const std::vector<CellPriority> evaluatedValues = [&]() {
        std::vector<CellPriority> values;
        values.reserve(count);
        for (const WorkCandidateInput& input : inputs)
            values.push_back(evaluator.evaluate(input.cell));
        return values;
    }();
    metrics.globalSortReferenceAllNsPerItem =
        measureWithSetup(
            reps,
            [&]() {
                return std::make_unique<std::vector<CellPriority>>(
                    evaluatedValues);
            },
            [&](auto& values) {
                std::sort(values->begin(), values->end());
                gSink ^= values->empty() ? 0u : values->front().workId();
                gSink ^= static_cast<std::uint64_t>(values->size());
            }) /
        countDouble * 1.0e9;

    // 6. Frontier expansion request emission for expandable work.
    std::vector<WorkCandidateInput> expandableInputs = inputs;
    for (WorkCandidateInput& input : expandableInputs) input.expandable = true;
    metrics.frontierExpansionNsPerItem =
        measureWithSetup(
            reps,
            [&]() {
                return makeQueuedScheduler(config, expandableInputs,
                                           snapshot);
            },
            [&](auto& scheduler) {
                const FrameScheduleResult expanded = scheduler->beginFrame(
                    snapshot,
                    FrameBudget(0u, FrameBudget::kUnlimited, 0u, 0u));
                gSink ^= expanded.frontierExpansions();
            }) /
        countDouble * 1.0e9;

    // 7. Full frame scheduling on pre-registered pending work (insertion
    // measured separately).
    metrics.fullFrameSelect16Ns =
        measureWithSetup(
            reps,
            [&]() { return makePendingScheduler(config, inputs); },
            [&](auto& scheduler) {
                const FrameScheduleResult result = scheduler->beginFrame(
                    snapshot,
                    FrameBudget(FrameBudget::kUnlimited, 32u, 16u, 256u));
                gSink ^= result.selectedItemCount() +
                         result.frontierExpansions() +
                         result.candidatesEvaluated();
            }) *
        1.0e9;

    // 8. Benchmark-only reference full frame: evaluate all Task B priorities,
    // globally sort all, take 16. No frontier or weighted-budget features.
    metrics.globalSortReferenceSelect16Ns =
        measureWithSetup(
            reps,
            [&]() {
                return std::make_unique<std::vector<CellPriority>>();
            },
            [&](auto& values) {
                values->clear();
                values->reserve(count);
                std::uint64_t localSink = 0u;
                for (const WorkCandidateInput& input : inputs)
                    values->push_back(evaluator.evaluate(input.cell));
                std::sort(values->begin(), values->end());
                const std::size_t take =
                    std::min<std::size_t>(16u, values->size());
                for (std::size_t i = 0; i < take; ++i)
                    localSink ^= (*values)[i].workId();
                gSink ^= localSink;
            }) *
        1.0e9;

    // 9. Bounded frame with finite budgets on pre-registered pending work.
    metrics.boundedFrameNs =
        measureWithSetup(
            reps,
            [&]() { return makePendingScheduler(config, inputs); },
            [&](auto& scheduler) {
                const FrameScheduleResult result = scheduler->beginFrame(
                    snapshot, FrameBudget(256u, 32u, 16u, 256u));
                gSink ^= result.selectedItemCount() +
                         result.frontierExpansions() +
                         result.candidatesEvaluated();
            }) *
        1.0e9;

    // 10. Fairness refresh update: all queued items re-evaluated with their
    // accumulated per-frame fairness bucket before selection.
    SchedulerConfig fairnessConfig = baseConfig();
    fairnessConfig.fairnessBucketPerDeferredFrame = 2u;
    fairnessConfig.fairnessBucketCap = 1000u;
    fairnessConfig.fairnessQuotaPeriodFrames = 8u;
    metrics.fairnessRefreshNsPerItem =
        measureWithSetup(
            reps,
            [&]() {
                return makeQueuedScheduler(fairnessConfig, inputs, snapshot);
            },
            [&](auto& scheduler) {
                const FrameScheduleResult result = scheduler->beginFrame(
                    snapshot,
                    FrameBudget(FrameBudget::kUnlimited, 0u, 0u, 0u));
                gSink ^= result.candidatesEvaluated() +
                         result.deferredItems();
            }) /
        countDouble * 1.0e9;

    // 11. Hysteresis policy overhead: 16 one-selection frames, retention 2
    // enabled vs retention 0 disabled, on pre-queued work.
    auto measureHysteresis = [&](std::uint32_t retentionFrames) {
        SchedulerConfig hysteresisConfig = baseConfig();
        hysteresisConfig.hysteresisRetentionFrames = retentionFrames;
        return measureWithSetup(
                   reps,
                   [&]() {
                       return makeQueuedScheduler(hysteresisConfig, inputs,
                                                  snapshot);
                   },
                   [&](auto& scheduler) {
                       std::uint64_t selected = 0u;
                       for (int frame = 0; frame < 16; ++frame) {
                           const FrameScheduleResult result =
                               scheduler->beginFrame(
                                   snapshot, FrameBudget(0u, 0u, 1u,
                                                         FrameBudget::kUnlimited));
                           selected += result.selectedItemCount();
                           gSink ^= result.selectedItemCount();
                       }
                       gSink ^= selected;
                   }) /
               16.0 * 1.0e9;
    };
    metrics.hysteresisDisabledSelectionNsPerSelection =
        measureHysteresis(0u);
    metrics.hysteresisSelectionNsPerSelection = measureHysteresis(2u);

    // 12. Resumption after budget exhaustion: bounded frames until all
    // registered pending/queued work is dispatched.
    metrics.resumptionNsPerItem =
        measureWithSetup(
            reps,
            [&]() { return makePendingScheduler(config, inputs); },
            [&](auto& scheduler) {
                std::uint64_t totalSelected = 0u;
                std::uint64_t frames = 0u;
                while ((scheduler->pendingCount() > 0u ||
                        scheduler->queuedValidCount() > 0u) &&
                       frames < static_cast<std::uint64_t>(count) + 16u) {
                    const FrameScheduleResult result =
                        scheduler->beginFrame(
                            snapshot,
                            FrameBudget(512u, 0u, 64u,
                                        FrameBudget::kUnlimited));
                    totalSelected += result.selectedItemCount();
                    ++frames;
                }
                gSink ^= totalSelected + frames;
            }) /
        countDouble * 1.0e9;

    // 13. Approximate heap overhead while scheduler holds all queued items.
#if defined(__GLIBC__) && defined(__GLIBC_PREREQ)
#if __GLIBC_PREREQ(2, 33)
    {
        const std::size_t before = mallinfo2().uordblks;
        {
            auto scheduler =
                makeQueuedScheduler(config, inputs, snapshot);
            const std::size_t after = mallinfo2().uordblks;
            metrics.approximateHeapBytesPerItem =
                after > before
                    ? static_cast<double>(after - before) / countDouble
                    : 0.0;
            gSink ^= scheduler->workCount();
        }
    }
#endif
#endif
    return metrics;
}

void writeJson(const std::string& path, const std::vector<SizeMetrics>& all,
               const CameraPrioritySnapshot& snapshot) {
    std::ofstream out(path);
    out << std::setprecision(10);
    out << "{\n";
    out << "  \"metadata\": {\n";
    out << "    \"task\": \"phase6b_task_c_hierarchical_work_queue\",\n";
    out << "    \"camera_snapshot_id\": " << snapshot.snapshotId() << ",\n";
    out << "    \"budgets\": {\n";
    out << "      \"full_frame_select16\": \"eval=unlimited,expansion=32,"
           "selection=16,dispatch=256\",\n";
    out << "      \"bounded_frame\": \"eval=256,expansion=32,selection=16,"
           "dispatch=256\",\n";
    out << "      \"resumption\": \"eval=512,expansion=0,selection=64,"
           "dispatch=unlimited\"\n";
    out << "    },\n";
    out << "    \"config\": {\"fairnessQuotaPeriodFrames\": 0, "
           "\"hysteresisRetentionFrames\": 0, "
           "\"fairnessRefreshPeriodFrames\": 8},\n";
    out << "    \"timing\": \"median wall-clock; per-item or per-selection "
           "metrics in ns; whole-frame metrics in ns; untimed setup before "
           "each timed repetition\",\n";
    out << "    \"reference\": \"benchmark-only full std::sort of all Task B "
           "priorities; not production scheduling code\",\n";
    out << "    \"memory\": \"approximate glibc mallinfo2 allocated-byte delta "
           "for inserted+queued scheduler; allocator-dependent\"\n";
    out << "  },\n";
    out << "  \"results\": [\n";
    for (std::size_t i = 0; i < all.size(); ++i) {
        const SizeMetrics& m = all[i];
        out << "    {\n";
        out << "      \"candidate_count\": " << m.count << ",\n";
        out << "      \"candidate_insertion_ns_per_item\": "
            << m.candidateInsertNsPerItem << ",\n";
        out << "      \"direct_task_b_evaluation_ns_per_item\": "
            << m.directEvaluationNsPerItem << ",\n";
        out << "      \"scheduler_eval_and_queue_insert_ns_per_item\": "
            << m.schedulerEvalQueueInsertNsPerItem << ",\n";
        out << "      \"queue_insertion_estimate_ns_per_item\": "
            << m.queueInsertionEstimateNsPerItem << ",\n";
        out << "      \"hierarchical_extraction_all_ns_per_item\": "
            << m.hierarchicalExtractionAllNsPerItem << ",\n";
        out << "      \"global_sort_reference_all_ns_per_item\": "
            << m.globalSortReferenceAllNsPerItem << ",\n";
        out << "      \"frontier_expansion_ns_per_item\": "
            << m.frontierExpansionNsPerItem << ",\n";
        out << "      \"full_frame_select16_ns\": " << m.fullFrameSelect16Ns
            << ",\n";
        out << "      \"global_sort_reference_select16_ns\": "
            << m.globalSortReferenceSelect16Ns << ",\n";
        out << "      \"bounded_frame_ns\": " << m.boundedFrameNs << ",\n";
        out << "      \"fairness_refresh_ns_per_item\": "
            << m.fairnessRefreshNsPerItem << ",\n";
        out << "      \"hysteresis_enabled_selection_ns_per_selection\": "
            << m.hysteresisSelectionNsPerSelection << ",\n";
        out << "      \"hysteresis_disabled_selection_ns_per_selection\": "
            << m.hysteresisDisabledSelectionNsPerSelection << ",\n";
        out << "      \"resumption_ns_per_item\": " << m.resumptionNsPerItem
            << ",\n";
        out << "      \"approximate_heap_bytes_per_item\": "
            << m.approximateHeapBytesPerItem << "\n";
        out << "    }" << (i + 1u < all.size() ? "," : "") << "\n";
    }
    out << "  ]\n";
    out << "}\n";
}

void printTable(const std::vector<SizeMetrics>& all) {
    std::printf(
        "\nPer-item timings (median ns/item; selection/selection in ns):\n");
    std::printf("%8s %10s %10s %10s %10s %10s %10s %10s %10s %10s %10s "
                "%10s\n",
                "N", "insert", "taskB_eval", "sched_eval", "queue_est",
                "hier_extr", "sort_all", "expand", "fair_refr", "hyst_on",
                "hyst_off", "resume");
    for (const SizeMetrics& m : all) {
        std::printf(
            "%8zu %10.1f %10.1f %10.1f %10.1f %10.1f %10.1f %10.1f %10.1f "
            "%10.1f %10.1f %10.1f\n",
            m.count, m.candidateInsertNsPerItem, m.directEvaluationNsPerItem,
            m.schedulerEvalQueueInsertNsPerItem,
            m.queueInsertionEstimateNsPerItem,
            m.hierarchicalExtractionAllNsPerItem,
            m.globalSortReferenceAllNsPerItem, m.frontierExpansionNsPerItem,
            m.fairnessRefreshNsPerItem,
            m.hysteresisSelectionNsPerSelection,
            m.hysteresisDisabledSelectionNsPerSelection,
            m.resumptionNsPerItem);
    }
    std::printf("\nWhole-frame reference comparison (median ms/frame):\n");
    std::printf("%8s %16s %14s %16s %12s\n", "N", "hier_full_ms",
                "sort_ref_ms", "hier_bounded_ms", "heap_B/item");
    for (const SizeMetrics& m : all) {
        std::printf("%8zu %16.4f %14.4f %16.4f %12.1f\n", m.count,
                    m.fullFrameSelect16Ns / 1.0e6,
                    m.globalSortReferenceSelect16Ns / 1.0e6,
                    m.boundedFrameNs / 1.0e6,
                    m.approximateHeapBytesPerItem);
    }
}

}  // namespace

int main(int argc, char** argv) {
    std::string logDir = "logs/camera-prioritized-morton/task-c";
    if (argc > 1) logDir = argv[1];
    const CameraPrioritySnapshot snapshot = makeSnapshot();
    const std::vector<std::size_t> sizes = {64,   256,   1024,  4096,
                                            16384, 65536};
    std::vector<SizeMetrics> all;
    all.reserve(sizes.size());
    for (std::size_t count : sizes) {
        const int reps = count <= 4096u ? 5 : (count <= 16384u ? 3 : 2);
        std::printf("benchmarking N=%zu (median of %d runs)...\n", count,
                    reps);
        std::fflush(stdout);
        all.push_back(benchmarkSize(count, reps, snapshot));
    }
    printTable(all);
    const std::string jsonPath =
        logDir + "/hierarchical_work_queue_benchmark.json";
    writeJson(jsonPath, all, snapshot);
    std::printf("\njson=%s\n", jsonPath.c_str());
    std::printf("sizeof WorkItem=%zu CellPriority=%zu CellPriorityInput=%zu "
                "WorkIdentity=%zu\n",
                sizeof(WorkItem), sizeof(CellPriority),
                sizeof(CellPriorityInput), sizeof(WorkIdentity));
    return 0;
}
