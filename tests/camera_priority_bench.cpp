// CPU-only benchmark for Phase 6B Task B camera priority evaluation.
// Deterministic inputs; wall-clock median timings and exact-vs-approximation
// distance error measurements. Writes camera_priority_benchmark.json under the
// supplied log directory. No Vulkan/GPU/runtime dependencies.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/geometry/octree/morton/MortonCode.hpp"
#include "src/geometry/octree/traversal/CameraPriorityEvaluator.hpp"
#include "src/geometry/octree/traversal/CameraPrioritySnapshot.hpp"
#include "src/geometry/octree/traversal/CameraPrioritySnapshotParameters.hpp"
#include "src/geometry/octree/traversal/CellPriority.hpp"
#include "src/geometry/octree/traversal/CellPriorityInput.hpp"
#include "src/geometry/octree/traversal/CellReadiness.hpp"

namespace {

using Clock = std::chrono::steady_clock;
volatile std::uint64_t gSink = 0;

std::uint64_t rngState = 0x123456789abcdef0ull;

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

template <typename Fn>
double medianNsPerOperation(Fn&& fn, std::uint64_t iterations, int reps) {
    fn(); // warm-up
    std::vector<double> samples;
    samples.reserve(static_cast<std::size_t>(reps));
    for (int rep = 0; rep < reps; ++rep) {
        const auto start = Clock::now();
        fn();
        const auto end = Clock::now();
        const double ns =
            std::chrono::duration<double, std::nano>(end - start).count();
        samples.push_back(iterations == 0u
                              ? 0.0
                              : ns / static_cast<double>(iterations));
    }
    std::sort(samples.begin(), samples.end());
    return samples[samples.size() / 2u];
}

double medianSortNs(std::vector<CellPriority> base, int reps) {
    double best = 0.0;
    std::vector<double> samples;
    samples.reserve(static_cast<std::size_t>(reps));
    for (int rep = 0; rep < reps; ++rep) {
        std::vector<CellPriority> copy = base;
        const auto start = Clock::now();
        std::sort(copy.begin(), copy.end());
        const auto end = Clock::now();
        const double ns =
            std::chrono::duration<double, std::nano>(end - start).count();
        gSink ^= copy.empty() ? 0u : copy.front().workId();
        samples.push_back(ns);
        if (rep == 0 || ns < best) best = ns;
    }
    std::sort(samples.begin(), samples.end());
    return samples[samples.size() / 2u];
}

} // namespace

int main(int argc, char** argv) {
    const std::string logDir = argc > 1 ? argv[1] : ".";
    constexpr int kReps = 5;
    constexpr std::size_t kCellCount = 16384u;
    constexpr std::uint64_t kIterations = 65536u;

    CameraPrioritySnapshotParameters params;
    params.snapshotId = 4242u;
    params.position = glm::vec3(-12.5f, 8.0f, 14.0f);
    params.forward = glm::normalize(glm::vec3(0.1f, -0.05f, -1.0f));
    params.right = glm::normalize(glm::cross(
        params.forward, glm::vec3(0.0f, 1.0f, 0.0f)));
    params.up = glm::normalize(
        glm::cross(params.right, params.forward));
    params.projectionType = CameraProjectionType::Perspective;
    params.projection = CameraPrioritySnapshot::vulkanPerspectiveMatrix(
        60.0, 1280.0 / 720.0, 0.1, 1024.0, true);
    params.viewportWidth = 1280u;
    params.viewportHeight = 720u;
    params.lodPixels = 8.0;

    CameraPrioritySnapshot snapshot;
    CameraPriorityStatus status = CameraPriorityStatus::Ok;
    if (!CameraPrioritySnapshot::tryCreate(params, snapshot, &status)) {
        std::cerr << "snapshot creation failed: "
                  << cameraPriorityStatusName(status) << "\n";
        return 1;
    }
    const CameraPriorityEvaluator evaluator(snapshot);

    std::vector<CellPriorityInput> cells;
    cells.reserve(kCellCount);
    const glm::dvec3 cameraPosition = snapshot.position();
    for (std::size_t i = 0; i < kCellCount; ++i) {
        CellPriorityInput cell;
        const glm::vec3 center(
            static_cast<float>(randomRange(-350.0, 350.0)),
            static_cast<float>(randomRange(-120.0, 120.0)),
            static_cast<float>(randomRange(-1000.0, -2.0)));
        const glm::vec3 half(
            static_cast<float>(randomRange(0.1, 12.0)),
            static_cast<float>(randomRange(0.1, 12.0)),
            static_cast<float>(randomRange(0.1, 12.0)));
        cell.boundsMin = center - half;
        cell.boundsMax = center + half;
        cell.layerId = static_cast<std::uint32_t>(i % 4u);
        cell.workId = 100000u + i;
        const std::uint32_t depth =
            static_cast<std::uint32_t>(i % 13u);
        const std::uint64_t side = std::uint64_t{1} << depth;
        MortonCode code;
        MortonCode::tryFromLocal(
            glm::i64vec3(static_cast<std::int64_t>(i % side),
                         static_cast<std::int64_t>((i / 3u) % side),
                         static_cast<std::int64_t>((i / 7u) % side)),
            depth, code);
        cell.morton = code;
        cell.currentEdgeLength = randomRange(0.25, 8.0);
        cell.desiredEdgeLength = randomRange(0.25, 8.0);
        cell.readiness = static_cast<CellReadiness>(
            static_cast<std::uint32_t>(i % 8u));
        cell.lodTargetScale = (i % 5u == 0u) ? 0.25 : 1.0;
        cell.fairnessAgeBucket =
            static_cast<std::uint32_t>(i % 16u);
        cells.push_back(cell);
    }

    std::vector<double> minDepths(cells.size(), 0.0);
    std::vector<double> maxDepths(cells.size(), 0.0);
    for (std::size_t i = 0; i < cells.size(); ++i)
        CameraPriorityEvaluator::depthInterval(snapshot, cells[i].boundsMin,
                                               cells[i].boundsMax,
                                               minDepths[i], maxDepths[i]);

    std::vector<CellPriority> results;
    results.reserve(cells.size());
    for (const CellPriorityInput& cell : cells)
        results.push_back(evaluator.evaluate(cell));
    for (const CellPriority& result : results) {
        if (!result.valid()) {
            std::cerr << "benchmark cell unexpectedly invalid\n";
            return 1;
        }
    }

    // Snapshot construction/validation timings.
    constexpr std::uint64_t kSnapshotIterations = 10000u;
    const double validateNs = medianNsPerOperation(
        [&]() {
            std::uint64_t sink = 0;
            for (std::uint64_t i = 0; i < kSnapshotIterations; ++i)
                sink += static_cast<std::uint64_t>(
                    static_cast<unsigned>(
                        CameraPrioritySnapshot::validate(params)));
            gSink = sink;
        },
        kSnapshotIterations, kReps);
    const double createNs = medianNsPerOperation(
        [&]() {
            std::uint64_t sink = 0;
            for (std::uint64_t i = 0; i < kSnapshotIterations; ++i) {
                CameraPrioritySnapshot s;
                CameraPriorityStatus st = CameraPriorityStatus::Ok;
                if (CameraPrioritySnapshot::tryCreate(params, s, &st))
                    sink += s.frustumPlanes().size();
            }
            gSink = sink;
        },
        kSnapshotIterations, kReps);

    // Component timings.
    const double aabbDistanceNs = medianNsPerOperation(
        [&]() {
            double sink = 0.0;
            for (std::uint64_t i = 0; i < kIterations; ++i) {
                const CellPriorityInput& c = cells[i % cells.size()];
                sink += CameraPriorityEvaluator::exactSquaredAabbDistance(
                    cameraPosition, c.boundsMin, c.boundsMax);
            }
            gSink = static_cast<std::uint64_t>(sink);
        },
        kIterations, kReps);
    const double depthNs = medianNsPerOperation(
        [&]() {
            double sink = 0.0;
            for (std::uint64_t i = 0; i < kIterations; ++i) {
                const CellPriorityInput& c = cells[i % cells.size()];
                double mn = 0.0;
                double mx = 0.0;
                CameraPriorityEvaluator::depthInterval(
                    snapshot, c.boundsMin, c.boundsMax, mn, mx);
                sink += mn + mx;
            }
            gSink = static_cast<std::uint64_t>(sink);
        },
        kIterations, kReps);
    const double frustumNs = medianNsPerOperation(
        [&]() {
            std::uint64_t sink = 0;
            for (std::uint64_t i = 0; i < kIterations; ++i) {
                const CellPriorityInput& c = cells[i % cells.size()];
                sink += static_cast<std::uint64_t>(
                    static_cast<unsigned>(
                        CameraPriorityEvaluator::classifyAabb(
                            snapshot, c.boundsMin, c.boundsMax)));
            }
            gSink = sink;
        },
        kIterations, kReps);
    const double footprintNs = medianNsPerOperation(
        [&]() {
            double sink = 0.0;
            for (std::uint64_t i = 0; i < kIterations; ++i) {
                const std::size_t index = i % cells.size();
                sink += CameraPriorityEvaluator::projectedPixelFootprint(
                    snapshot, cells[index].boundsMin,
                    cells[index].boundsMax, minDepths[index]);
            }
            gSink = static_cast<std::uint64_t>(sink);
        },
        kIterations, kReps);
    const double evaluateNs = medianNsPerOperation(
        [&]() {
            double sink = 0.0;
            for (std::uint64_t i = 0; i < kIterations; ++i) {
                const CellPriority r =
                    evaluator.evaluate(cells[i % cells.size()]);
                sink += r.squaredAabbDistance() +
                        static_cast<double>(r.detailDeficitBand());
            }
            gSink = static_cast<std::uint64_t>(sink);
        },
        kIterations, kReps);

    // Comparator timing.
    constexpr std::uint64_t kCompareIterations = 500000u;
    const double compareNs = medianNsPerOperation(
        [&]() {
            std::uint64_t sink = 0;
            for (std::uint64_t i = 0; i < kCompareIterations; ++i) {
                const CellPriority& a =
                    results[(i * 7u) % results.size()];
                const CellPriority& b =
                    results[(i * 13u + 17u) % results.size()];
                const std::strong_ordering order =
                    CellPriority::comparePriority(a, b);
                sink += order == std::strong_ordering::less
                            ? 1u
                            : (order == std::strong_ordering::greater ? 2u
                                                                      : 0u);
            }
            gSink = sink;
        },
        kCompareIterations, kReps);

    // Sorting cost for several collection sizes.
    const std::array<std::size_t, 5> sortSizes = {64u, 256u, 1024u, 4096u,
                                                  16384u};
    std::array<double, 5> sortNs{};
    for (std::size_t s = 0; s < sortSizes.size(); ++s) {
        std::vector<CellPriority> base(results.begin(),
                                       results.begin() +
                                           static_cast<std::ptrdiff_t>(
                                               sortSizes[s]));
        sortNs[s] = medianSortNs(base, kReps);
    }

    // Exact AABB distance vs centre-distance and bounding-sphere
    // approximations on a deterministic subset.
    constexpr std::size_t kApproxSamples = 4096u;
    double centerAbsErrorSum = 0.0;
    double centerMaxAbsError = 0.0;
    double sphereAbsErrorSum = 0.0;
    double sphereMaxAbsError = 0.0;
    std::uint64_t centerOverestimates = 0;
    std::uint64_t sphereUnderestimates = 0;
    for (std::size_t i = 0; i < kApproxSamples; ++i) {
        const CellPriorityInput& c = cells[i % cells.size()];
        const glm::dvec3 center =
            0.5 * (glm::dvec3(c.boundsMin) + glm::dvec3(c.boundsMax));
        const glm::dvec3 half =
            0.5 * (glm::dvec3(c.boundsMax) - glm::dvec3(c.boundsMin));
        const glm::dvec3 offset = center - glm::dvec3(cameraPosition);
        const double centerSq = glm::dot(offset, offset);
        const double radius = glm::length(half);
        const double sphereDistance =
            std::max(0.0, glm::length(offset) - radius);
        const double sphereSq = sphereDistance * sphereDistance;
        const double exactSq =
            CameraPriorityEvaluator::exactSquaredAabbDistance(
                cameraPosition, c.boundsMin, c.boundsMax);
        const double centerErr = std::fabs(centerSq - exactSq);
        const double sphereErr = std::fabs(sphereSq - exactSq);
        centerAbsErrorSum += centerErr;
        sphereAbsErrorSum += sphereErr;
        centerMaxAbsError = std::max(centerMaxAbsError, centerErr);
        sphereMaxAbsError = std::max(sphereMaxAbsError, sphereErr);
        if (centerSq > exactSq) ++centerOverestimates;
        if (sphereSq < exactSq) ++sphereUnderestimates;
    }
    const double centerMeanAbsError =
        centerAbsErrorSum / static_cast<double>(kApproxSamples);
    const double sphereMeanAbsError =
        sphereAbsErrorSum / static_cast<double>(kApproxSamples);

    // Approximation timing for completeness.
    const double centerTimingNs = medianNsPerOperation(
        [&]() {
            double sink = 0.0;
            for (std::uint64_t i = 0; i < kIterations; ++i) {
                const CellPriorityInput& c = cells[i % cells.size()];
                const glm::dvec3 center =
                    0.5 * (glm::dvec3(c.boundsMin) +
                           glm::dvec3(c.boundsMax));
                const glm::dvec3 offset = center - glm::dvec3(cameraPosition);
                sink += glm::dot(offset, offset);
            }
            gSink = static_cast<std::uint64_t>(sink);
        },
        kIterations, kReps);
    const double sphereTimingNs = medianNsPerOperation(
        [&]() {
            double sink = 0.0;
            for (std::uint64_t i = 0; i < kIterations; ++i) {
                const CellPriorityInput& c = cells[i % cells.size()];
                const glm::dvec3 center =
                    0.5 * (glm::dvec3(c.boundsMin) +
                           glm::dvec3(c.boundsMax));
                const glm::dvec3 half =
                    0.5 * (glm::dvec3(c.boundsMax) -
                           glm::dvec3(c.boundsMin));
                const glm::dvec3 offset = center - glm::dvec3(cameraPosition);
                const double radius = glm::length(half);
                const double d =
                    std::max(0.0, glm::length(offset) - radius);
                sink += d * d;
            }
            gSink = static_cast<std::uint64_t>(sink);
        },
        kIterations, kReps);

    const std::string jsonPath = logDir + "/camera_priority_benchmark.json";
    std::ofstream out(jsonPath);
    if (!out) {
        std::cerr << "cannot write " << jsonPath << "\n";
        return 1;
    }
    out << std::setprecision(9);
    out << "{\n";
    out << "  \"benchmark\": \"camera_priority_task_b\",\n";
    out << "  \"cells\": " << kCellCount << ",\n";
    out << "  \"comparison_iterations\": " << kIterations << ",\n";
    out << "  \"comparator_iterations\": " << kCompareIterations << ",\n";
    out << "  \"snapshot_iterations\": " << kSnapshotIterations << ",\n";
    out << "  \"timing_repetitions\": " << kReps << ",\n";
    out << "  \"timing_method\": \"single-process steady_clock median of 5 repetitions after 1 warm-up; CPU-only microbenchmark; not frame time\",\n";
    out << "  \"snapshot_validate_ns_per_op\": " << validateNs << ",\n";
    out << "  \"snapshot_create_ns_per_op\": " << createNs << ",\n";
    out << "  \"exact_aabb_distance_ns_per_op\": " << aabbDistanceNs
        << ",\n";
    out << "  \"depth_interval_ns_per_op\": " << depthNs << ",\n";
    out << "  \"frustum_classification_ns_per_op\": " << frustumNs << ",\n";
    out << "  \"projected_footprint_ns_per_op\": " << footprintNs << ",\n";
    out << "  \"full_evaluation_ns_per_op\": " << evaluateNs << ",\n";
    out << "  \"priority_compare_ns_per_op\": " << compareNs << ",\n";
    out << "  \"sorting\": {\n";
    for (std::size_t s = 0; s < sortSizes.size(); ++s) {
        out << "    \"" << sortSizes[s] << "\": " << sortNs[s]
            << (s + 1u < sortSizes.size() ? "," : "") << "\n";
    }
    out << "  },\n";
    out << "  \"distance_approximation\": {\n";
    out << "    \"samples\": " << kApproxSamples << ",\n";
    out << "    \"center_mean_abs_squared_error\": " << centerMeanAbsError
        << ",\n";
    out << "    \"center_max_abs_squared_error\": " << centerMaxAbsError
        << ",\n";
    out << "    \"center_overestimate_fraction\": "
        << static_cast<double>(centerOverestimates) /
               static_cast<double>(kApproxSamples)
        << ",\n";
    out << "    \"sphere_mean_abs_squared_error\": " << sphereMeanAbsError
        << ",\n";
    out << "    \"sphere_max_abs_squared_error\": " << sphereMaxAbsError
        << ",\n";
    out << "    \"sphere_underestimate_fraction\": "
        << static_cast<double>(sphereUnderestimates) /
               static_cast<double>(kApproxSamples)
        << ",\n";
    out << "    \"center_distance_ns_per_op\": " << centerTimingNs << ",\n";
    out << "    \"sphere_distance_ns_per_op\": " << sphereTimingNs << "\n";
    out << "  },\n";
    out << "  \"limitations\": \"wall-clock single-host CPU microbenchmark; "
           "inputs dense random boxes rather than real octree cells; no "
           "GPU, queue, upload or rendering measurement; error values are "
           "squared-distance differences from exact AABB distance\"\n";
    out << "}\n";
    out.close();

    std::cout << std::setprecision(6);
    std::cout << "cells=" << kCellCount << " iterations=" << kIterations
              << " comparator_iterations=" << kCompareIterations
              << " snapshot_iterations=" << kSnapshotIterations << "\n";
    std::cout << "snapshot_validate_ns=" << validateNs
              << " snapshot_create_ns=" << createNs << "\n";
    std::cout << "exact_aabb_distance_ns=" << aabbDistanceNs
              << " depth_interval_ns=" << depthNs
              << " frustum_classification_ns=" << frustumNs
              << " projected_footprint_ns=" << footprintNs << "\n";
    std::cout << "full_evaluation_ns=" << evaluateNs
              << " priority_compare_ns=" << compareNs << "\n";
    for (std::size_t s = 0; s < sortSizes.size(); ++s)
        std::cout << "sort_" << sortSizes[s] << "_ns=" << sortNs[s]
                  << "\n";
    std::cout << "distance_approx center_mean_abs_sq_err="
              << centerMeanAbsError
              << " center_max_abs_sq_err=" << centerMaxAbsError
              << " sphere_mean_abs_sq_err=" << sphereMeanAbsError
              << " sphere_max_abs_sq_err=" << sphereMaxAbsError << "\n";
    std::cout << "distance_approx_timing center_ns=" << centerTimingNs
              << " sphere_ns=" << sphereTimingNs << "\n";
    std::cout << "json=" << jsonPath << "\n";
    return 0;
}
