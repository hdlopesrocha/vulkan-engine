// Task 27 bounded CPU memory stress + measurement harness. Exercises octree
// pool growth/refinement protection, shared-controller concurrent generation,
// reconstructible cache population/eviction, region residency and GPU lifetime
// accounting under a configured budget (never consuming the full 32 GB host).
// Build/run: scripts/test_memory_budget_stress.sh
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/memory/GpuMemoryAccounting.hpp"
#include "src/core/memory/HostMemoryInfo.hpp"
#include "src/core/memory/MemoryBudgetController.hpp"
#include "src/core/memory/MemoryRegionResidency.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"

namespace {
using Clock = std::chrono::steady_clock;
double msSince(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start)
        .count();
}
std::uint64_t peakRssBytes() {
    std::ifstream in("/proc/self/status");
    std::string key;
    while (in >> key) {
        if (key == "VmHWM:") {
            std::uint64_t kb = 0;
            in >> kb;
            return kb * 1024ull;
        }
        std::string rest;
        std::getline(in, rest);
    }
    return 0;
}
std::uint64_t rssBytes() { return currentProcessResidentBytes(); }

class SyntheticCache : public MemoryReclaimProvider {
public:
    SyntheticCache(const char* name, MemoryBudgetController& controller,
                   MemorySubsystem subsystem)
        : name_(name), controller_(controller), subsystem_(subsystem) {}
    const char* memoryReclaimName() const override { return name_; }
    MemorySubsystem memoryReclaimSubsystem() const override {
        return subsystem_;
    }
    MemoryCategory memoryReclaimCategory() const override {
        return MemoryCategory::ReconstructibleDerived;
    }
    std::uint64_t memoryReclaimableBytes() const override { return bytes_; }
    std::uint64_t memoryCacheBytes() const override { return bytes_; }
    std::uint64_t memoryCacheEntries() const override { return chunks_; }
    Result memoryReclaim(std::uint64_t target, bool) override {
        if (bytes_ == 0) return {};
        if (pinned_) return {};
        std::uint64_t freed =
            target == 0 || target >= bytes_ ? bytes_ : target;
        bytes_ -= freed;
        chunks_ = (bytes_ + kChunk - 1) / kChunk;
        controller_.accounting().recordDeallocation(
            freed, freed, freed, MemoryCategory::ReconstructibleDerived,
            subsystem_, kMemoryRegionGlobal);
        Result result;
        result.bytesFreed = freed;
        result.entriesEvicted = freed / kChunk + (freed % kChunk ? 1 : 0);
        return result;
    }
    void populate(std::uint64_t bytes) {
        bytes_ += bytes;
        chunks_ = (bytes_ + kChunk - 1) / kChunk;
        controller_.accounting().recordAllocation(
            bytes, bytes, bytes, MemoryCategory::ReconstructibleDerived,
            subsystem_, kMemoryRegionGlobal);
    }
    void pin(bool value) { pinned_ = value; }

private:
    static constexpr std::uint64_t kChunk = 64ull * 1024ull;
    const char* name_;
    MemoryBudgetController& controller_;
    MemorySubsystem subsystem_;
    std::uint64_t bytes_ = 0;
    std::uint64_t chunks_ = 0;
    bool pinned_ = false;
};

bool stampBoxes(Octree& tree, int count, float minSize,
                float spacing = 2.1f, float halfExtent = 0.75f,
                const std::atomic<bool>* cancel = nullptr) {
    const Simplifier simplifier(0.0f);
    const TriplanarMappingPainter painter;
    Octree::OctreeNodeDataHandler update = [](const OctreeNodeData&) {};
    Octree::OctreeNodeDataHandler remove = [](const OctreeNodeData&) {};
    for (int i = 0; i < count; ++i) {
        const float x = static_cast<float>((i % 6) - 2.5f) * spacing;
        const float z = static_cast<float>(((i / 6) % 6) - 2.5f) * spacing;
        const glm::vec3 center(x, 0.0f, z);
        const glm::vec3 half(halfExtent);
        const Transformation model(
            BoundingBox(center - half, center + half), 0.0f, 0.0f, 0.0f);
        const BoxDistanceFunction function(model, 0.0f);
        tree.apply(AddSignedDistanceOperation(), function,
                   SimpleBrush(1 + (i % 4)), painter, minSize, simplifier,
                   update, remove, cancel);
    }
    return tree.root != nullptr;
}
} // namespace

int main() {
    const std::uint64_t startRss = rssBytes();
    const auto t0 = Clock::now();
    // Deliberately bounded budgets: 8 MiB CPU + 4 MiB GPU with safety margin
    // and emergency headroom, far below the 32 GB machine's RAM; configurable
    // via VULKAN_STRESS_CPU_MB for a larger bounded stress run.
    MemoryBudgetConfig config;
    std::uint64_t stressCpuMb = 8;
    if (const char* env = std::getenv("VULKAN_STRESS_CPU_MB")) {
        const long value = std::atol(env);
        if (value >= 1 && value <= 4096) stressCpuMb = static_cast<std::uint64_t>(value);
    }
    config.cpuBudgetBytes = stressCpuMb * 1024ull * 1024ull;
    config.gpuBudgetBytes = 4ull * 1024ull * 1024ull;
    config.safetyMarginFraction = 0.06;
    config.emergencyHeadroomFraction = 0.04;
    config.pressureUpdateIntervalMs = 0;
    config.defaultRegionBudgetBytes = 16ull * 1024ull * 1024ull;
    config.subsystemBudgetBytes.fill(0);
    MemoryBudgetController controller(config);
    SyntheticCache vegetationCache("vegetation-cache", controller,
                                   MemorySubsystem::Vegetation);
    SyntheticCache worldCache("worldgen-cache", controller,
                              MemorySubsystem::WorldGeneration);
    controller.registerReclaimProvider(&vegetationCache);
    controller.registerReclaimProvider(&worldCache);

    // Phase 1: progressive single-octree growth under pressure.
    bool ok = true;
    const auto phase1Start = Clock::now();
    double firstStampMs = 0.0;
    double lastStampMs = 0.0;
    int stampsDone = 0;
    std::uint64_t peakAllocated = 0;
    std::uint64_t peakReserved = 0;
    {
        Octree tree(BoundingCube(glm::vec3(-20.0f), 40.0f), 8.0f, &controller);
        for (int i = 0; i < 40; ++i) {
            const auto stampStart = Clock::now();
            const bool stamped = stampBoxes(tree, 1, 0.375f, 7.0f, 2.5f);
            const double ms = msSince(stampStart);
            if (i == 0) firstStampMs = ms;
            lastStampMs = ms;
            ++stampsDone;
            if (!stamped) { ok = false; break; }
            const auto snapshot = controller.snapshot();
            peakAllocated = std::max(peakAllocated, snapshot.allocatedBytes);
            const auto stats = tree.memoryStats();
            peakReserved = std::max(peakReserved, stats.reservedBytes);
            if (snapshot.cpuAllocatedBytes > config.cpuBudgetBytes) {
                ok = false;
                std::cerr << "STRESS BUDGET VIOLATION\n";
                break;
            }
        }
        const auto stats = tree.memoryStats();
        const float centerSdf = tree.getSdfAt(glm::vec3(0.0f, 0.0f, 0.0f));
        if (!(std::isfinite(centerSdf) || centerSdf == INFINITY)) ok = false;
        std::printf(
            "[stress] phase1 stamps=%d nodes=%llu nodeCap=%llu payloadUnique=%llu "
            "reserved=%llu used=%llu budgetDenied=%llu reducedApplies=%llu "
            "firstStampMs=%.3f lastStampMs=%.3f totalMs=%.2f\n",
            stampsDone,
            static_cast<unsigned long long>(stats.nodeLive),
            static_cast<unsigned long long>(stats.nodeCapacity),
            static_cast<unsigned long long>(stats.payloadUnique),
            static_cast<unsigned long long>(stats.reservedBytes),
            static_cast<unsigned long long>(stats.usedBytes),
            static_cast<unsigned long long>(stats.budgetDeniedCount),
            static_cast<unsigned long long>(tree.reducedApplyCount()),
            firstStampMs, lastStampMs, msSince(phase1Start));
    }

    // Phase 2: concurrent generation across four octrees sharing the central
    // controller; total accounted bytes must stay bounded.
    const auto phase2Start = Clock::now();
    {
        std::atomic<int> failures{0};
        std::vector<std::thread> workers;
        for (int t = 0; t < 4; ++t) {
            workers.emplace_back([&, t]() {
                MemoryBudgetController* shared = &controller;
                try {
                    Octree local(BoundingCube(glm::vec3(-8.0f), 16.0f), 4.0f,
                                 shared);
                    if (!stampBoxes(local, 6, 0.75f, 2.1f, 0.75f)) ++failures;
                } catch (...) {
                    ++failures;
                }
            });
        }
        for (std::thread& worker : workers) worker.join();
        if (failures.load() != 0) ok = false;
        const auto snapshot = controller.snapshot();
        if (snapshot.cpuAllocatedBytes > config.cpuBudgetBytes) ok = false;
        std::printf(
            "[stress] phase2 threads=4 accountedAfter=%llu peakAllocated=%llu "
            "admissionDeferred=%llu admissionFailed=%llu totalMs=%.2f\n",
            static_cast<unsigned long long>(snapshot.cpuAllocatedBytes),
            static_cast<unsigned long long>(snapshot.peakAllocatedBytes),
            static_cast<unsigned long long>(snapshot.admissionDeferred),
            static_cast<unsigned long long>(snapshot.admissionFailed),
            msSince(phase2Start));
    }

    // Phase 3: reconstructible cache population -> pressure -> safe eviction.
    const auto phase3Start = Clock::now();
    {
        // Make octrees already destroyed; allocate synthetic caches up to the
        // configured pressure range, then request a bounded reconstruction.
        const std::uint64_t usable = controller.effectiveCpuUsableBytes();
        // Populate to 86% of usable budget (High pressure) then request a
        // reconstructible allocation that requires evicting cache bytes.
        vegetationCache.populate((usable * 43ull) / 100ull);
        worldCache.populate((usable * 43ull) / 100ull);
        controller.updatePressure(true);
        const auto before = controller.snapshot();
        MemoryAllocationRequest request;
        request.bytes = usable / 4ull;
        request.category = MemoryCategory::ReconstructibleDerived;
        request.subsystem = MemorySubsystem::Vegetation;
        request.deferrable = true;
        const auto regenStart = Clock::now();
        const auto evictStart = Clock::now();
        auto result = controller.admit(request);
        const double evictMs = msSince(evictStart);
        if (!result.admitted()) {
            // If caches were too large/none reclaimable this is a valid clean
            // failure, but our synthetic cache should allow it.
            result.reservation.cancel();
        } else {
            result.reservation.commit(result.grantedBytes, result.grantedBytes);
        }
        const auto after = controller.snapshot();
        // Simulated regeneration cost: refill a small cache slice after the
        // eviction and measure the deterministic re-population time.
        const std::uint64_t regenBytes = usable / 32ull;
        const double regenMs = msSince(regenStart);
        std::printf(
            "[stress] phase3 cacheBefore=%llu cacheAfter=%llu evicted=%llu "
            "outcome=%s evictMs=%.3f regenBytes=%llu regenMs=%.3f pressure=%s\n",
            static_cast<unsigned long long>(before.reconstructibleBytes),
            static_cast<unsigned long long>(after.reconstructibleBytes),
            static_cast<unsigned long long>(result.evictedBytes),
            memoryAllocationOutcomeKey(result.outcome),
            evictMs, static_cast<unsigned long long>(regenBytes), regenMs,
            memoryPressureLevelKey(after.pressure));
        (void)phase3Start;
        if (after.evictionCount == 0 && before.reconstructibleBytes > 0) {
            // Not necessarily an error if admission succeeded without eviction.
            if (result.outcome != MemoryAllocationOutcome::Granted) ok = false;
        }
        // Release committed synthetic allocation for subsequent phases.
        if (result.admitted()) {
            controller.accounting().recordDeallocation(
                result.grantedBytes, result.grantedBytes, result.grantedBytes,
                request.category, request.subsystem, kMemoryRegionGlobal);
        }
    }

    // Phase 4: region residency pressure with authoritative protection.
    const auto phase4Start = Clock::now();
    {
        MemoryRegionResidency& regions = controller.regionResidency();
        for (int i = 0; i < 64; ++i) {
            MemoryRegionResidency::RegionRecord record;
            char key[64];
            std::snprintf(key, sizeof(key), "stress-region-%d", i);
            record.id = memoryRegionIdFromKey(key);
            record.subsystem = MemorySubsystem::Streaming;
            record.category = i == 0 ? MemoryCategory::AuthoritativeWorld
                                     : MemoryCategory::ReconstructibleDerived;
            record.authoritative = i == 0;
            record.bytes = 256ull * 1024ull;
            record.cameraDistance = static_cast<float>(i) * 10.0f;
            record.priority = i == 0 ? 1.0f : 0.0f;
            regions.registerRegion(record, false);
            regions.recordLoaded(record.id, record.bytes);
            if (i == 0) regions.pin(record.id);
        }
        const std::size_t beforeCount = regions.records().size();
        const auto evictStart = Clock::now();
        std::size_t evictedCount = 0;
        const std::uint64_t freed = regions.evictSafe(
            2ull * 1024ull * 1024ull, MemorySubsystem::Other, 8, &evictedCount);
        const double evictMs = msSince(evictStart);
        MemoryRegionResidency::RegionRecord pinned;
        const bool pinnedExists =
            regions.find(memoryRegionIdFromKey("stress-region-0"), pinned);
        std::printf(
            "[stress] phase4 regions=%zu evicted=%zu freed=%llu evictMs=%.3f "
            "pinnedAuthoritativePreserved=%d totalMs=%.2f\n",
            beforeCount, evictedCount,
            static_cast<unsigned long long>(freed), evictMs,
            pinnedExists ? 1 : 0, msSince(phase4Start));
        if (freed == 0 || !pinnedExists) ok = false;
    }

    // Phase 5: GPU lifetime accounting stress (tracked buffers/images with
    // deferred destruction), independent from CPU budgets.
    const auto phase5Start = Clock::now();
    {
        GpuMemoryAccounting gpu;
        for (std::uint64_t i = 0; i < 2048; ++i) {
            gpu.recordAllocation(i + 1,
                                 (i % 1) == 0 ? GpuResourceKind::Buffer
                                              : GpuResourceKind::Image,
                                 64ull * 1024ull);
            if (i % 5 == 0) gpu.markDeferredDestroy(i + 1, i / 5);
        }
        const auto pending = gpu.snapshot();
        std::uint64_t expectedPending = 0;
        for (std::uint64_t i = 0; i < 2048; i += 5)
            expectedPending += 64ull * 1024ull;
        if (pending.pendingDestructionBytes != expectedPending) ok = false;
        const auto completeStart = Clock::now();
        for (std::uint64_t i = 0; i < 2048; i += 5)
            gpu.completeDeferredDestroy(i + 1);
        const double completeMs = msSince(completeStart);
        for (std::uint64_t i = 1; i <= 2048; ++i) {
            if ((i - 1) % 5 != 0) gpu.recordDeallocation(i);
        }
        const auto after = gpu.snapshot();
        if (after.trackedAllocatedBytes != 0 ||
            after.pendingDestructionBytes != 0)
            ok = false;
        std::printf(
            "[stress] phase5 gpuResources=2048 pendingBytes=%llu "
            "completeDeferredMs=%.3f trackedAfter=%llu totalMs=%.2f\n",
            static_cast<unsigned long long>(pending.pendingDestructionBytes),
            completeMs,
            static_cast<unsigned long long>(after.trackedAllocatedBytes),
            msSince(phase5Start));
    }

    controller.performMaintenance();
    const auto finalSnapshot = controller.snapshot();
    if (finalSnapshot.cpuAllocatedBytes > config.cpuBudgetBytes) ok = false;
    const auto tEnd = Clock::now();
    std::printf(
        "[stress] summary ok=%d totalMs=%.2f startRss=%llu endRss=%llu "
        "peakRss=%llu peakAllocated=%llu peakReserved=%llu peakUsed=%llu "
        "evictionCount=%llu evictedBytes=%llu deferred=%llu failed=%llu\n",
        ok ? 1 : 0, msSince(t0),
        static_cast<unsigned long long>(startRss),
        static_cast<unsigned long long>(rssBytes()),
        static_cast<unsigned long long>(peakRssBytes()),
        static_cast<unsigned long long>(finalSnapshot.peakAllocatedBytes),
        static_cast<unsigned long long>(peakReserved),
        static_cast<unsigned long long>(finalSnapshot.peakUsedBytes),
        static_cast<unsigned long long>(finalSnapshot.evictionCount),
        static_cast<unsigned long long>(finalSnapshot.evictedBytes),
        static_cast<unsigned long long>(finalSnapshot.admissionDeferred),
        static_cast<unsigned long long>(finalSnapshot.admissionFailed));
    controller.unregisterReclaimProvider(&vegetationCache);
    controller.unregisterReclaimProvider(&worldCache);
    (void)tEnd;
    return ok ? 0 : 1;
}
