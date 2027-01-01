// Task 27-29 bounded runtime stress/performance harness (CPU-only).
//
// Progressively exercises octree growth/deduplication, concurrent generation,
// reconstructible-cache eviction/reconstruction, region residency, admission
// outcomes/cancellation, GPU deferred-lifetime accounting, deterministic
// geological evolution and Task 29 timeline random access/checkpoints/
// branching/regions/serialization under configurable, strictly bounded
// budgets. Never consumes the full host RAM: VULKAN_VALIDATION_SCALE (1..4)
// scales work and budgets linearly within a hard 512 MiB CPU cap.
//
// Build/run: scripts/test_memory_geology_runtime_stress.sh
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/memory/GpuMemoryAccounting.hpp"
#include "src/core/memory/HostMemoryInfo.hpp"
#include "src/core/memory/MemoryAccounting.hpp"
#include "src/core/memory/MemoryAllocationOutcome.hpp"
#include "src/core/memory/MemoryBudgetConfig.hpp"
#include "src/core/memory/MemoryBudgetController.hpp"
#include "src/core/memory/MemoryRegionResidency.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/world/geotime/GeologicalEvent.hpp"
#include "src/world/geotime/GeologicalEventType.hpp"
#include "src/world/geotime/GeologicalHistoryTimeline.hpp"
#include "src/world/geotime/GeologicalPreset.hpp"
#include "src/world/geotime/GeologicalTimeMachine.hpp"
#include "src/world/geotime/GeologicalTimePoint.hpp"
#include "src/world/geotime/GeologicalTimelineConfig.hpp"

namespace {
using Clock = std::chrono::steady_clock;

double msSince(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start)
        .count();
}
std::uint64_t rssBytes() { return currentProcessResidentBytes(); }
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

struct LatencyStats {
    double minMs = 0.0;
    double p50Ms = 0.0;
    double p95Ms = 0.0;
    double maxMs = 0.0;
    double meanMs = 0.0;
};
LatencyStats latencyStats(std::vector<double> values) {
    LatencyStats out;
    if (values.empty()) return out;
    std::sort(values.begin(), values.end());
    const auto at = [&](double q) {
        const std::size_t idx = std::min(
            values.size() - 1,
            static_cast<std::size_t>(q * static_cast<double>(values.size() - 1)));
        return values[idx];
    };
    out.minMs = values.front();
    out.p50Ms = at(0.50);
    out.p95Ms = at(0.95);
    out.maxMs = values.back();
    double sum = 0.0;
    for (double v : values) sum += v;
    out.meanMs = sum / static_cast<double>(values.size());
    return out;
}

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
        ++reclaimCalls;
        if (bytes_ == 0 || pinned_) return {};
        const std::uint64_t freed =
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
    std::uint64_t drain() {
        const std::uint64_t remaining = bytes_;
        if (remaining == 0) return 0;
        bytes_ = 0;
        chunks_ = 0;
        controller_.accounting().recordDeallocation(
            remaining, remaining, remaining,
            MemoryCategory::ReconstructibleDerived, subsystem_,
            kMemoryRegionGlobal);
        return remaining;
    }
    std::uint64_t reclaimCalls = 0;

private:
    static constexpr std::uint64_t kChunk = 64ull * 1024ull;
    const char* name_;
    MemoryBudgetController& controller_;
    MemorySubsystem subsystem_;
    std::uint64_t bytes_ = 0;
    std::uint64_t chunks_ = 0;
    bool pinned_ = false;
};

class AuthoritativeProvider : public MemoryReclaimProvider {
public:
    const char* memoryReclaimName() const override { return "authoritative"; }
    MemorySubsystem memoryReclaimSubsystem() const override {
        return MemorySubsystem::Octree;
    }
    MemoryCategory memoryReclaimCategory() const override {
        return MemoryCategory::AuthoritativeWorld;
    }
    std::uint64_t memoryReclaimableBytes() const override { return 4096; }
    std::uint64_t memoryCacheBytes() const override { return 4096; }
    std::uint64_t memoryCacheEntries() const override { return 1; }
    Result memoryReclaim(std::uint64_t, bool) override {
        ++calls;
        return {};
    }
    int calls = 0;
};

class SyntheticSurface : public HeightFunction, public SignedDistanceFunction {
public:
    float getHeightAt(float x, float z) const override {
        return 170.0f + 140.0f * std::sin(x * 0.006f) *
                            std::cos(z * 0.005f) +
               35.0f * std::sin((x + z) * 0.004f);
    }
    float distance(const glm::vec3& p) const override {
        return p.y - getHeightAt(p.x, p.z);
    }
    bool isInfinite() const override { return true; }
    ContainmentType check(const BoundingCube&) const override {
        return ContainmentType::Intersects;
    }
    bool isContained(const BoundingCube&) const override { return false; }
};

bool stampBoxes(Octree& tree, int count, float minSize,
                float spacing = 2.1f, float halfExtent = 0.75f,
                std::vector<double>* latencies = nullptr) {
    const Simplifier simplifier(0.0f);
    const TriplanarMappingPainter painter;
    Octree::OctreeNodeDataHandler update = [](const OctreeNodeData&) {};
    Octree::OctreeNodeDataHandler remove = [](const OctreeNodeData&) {};
    for (int i = 0; i < count; ++i) {
        const auto start = Clock::now();
        const float x = static_cast<float>((i % 10) - 4.5f) * spacing;
        const float z = static_cast<float>(((i / 10) % 10) - 4.5f) * spacing;
        const glm::vec3 center(x, 0.0f, z);
        const glm::vec3 half(halfExtent);
        const Transformation model(
            BoundingBox(center - half, center + half), 0.0f, 0.0f, 0.0f);
        const BoxDistanceFunction function(model, 0.0f);
        tree.apply(AddSignedDistanceOperation(), function,
                   SimpleBrush(1 + (i % 4)), painter, minSize, simplifier,
                   update, remove, nullptr);
        if (latencies) latencies->push_back(msSince(start));
    }
    return tree.root != nullptr;
}

GeologicalTimelineConfig historyConfig() {
    GeologicalTimelineConfig config;
    config.enabled = true;
    config.seed = 0x29292026u;
    config.startAgeMa = 20.0;
    config.endAgeMa = 0.0;
    config.resolutionMeters = 128.0f;
    config.waterLevelMeters = 40.0f;
    config.initialSubstrateThicknessMeters = 512.0f;
    config.checkpointIntervalYears = 2.0e6;
    config.maxCheckpoints = 4;
    config.substrateRockType = GeologicalRockType::Granite;
    GeologicalEvent uplift;
    uplift.id = "uplift";
    uplift.label = "Uplift";
    uplift.type = GeologicalEventType::MountainBuilding;
    uplift.startTimeYears = 0.0;
    uplift.durationYears = 2.0e6;
    uplift.verticalDisplacementMeters = 160.0f;
    GeologicalEvent fold;
    fold.id = "folding";
    fold.label = "Folding";
    fold.type = GeologicalEventType::Folding;
    fold.startTimeYears = 2.0e6;
    fold.durationYears = 2.0e6;
    fold.foldAmplitudeMeters = 55.0f;
    fold.foldWavelengthMeters = 480.0f;
    fold.dependencies = {"uplift"};
    GeologicalEvent weather;
    weather.id = "weathering";
    weather.label = "Weathering";
    weather.type = GeologicalEventType::Weathering;
    weather.startTimeYears = 4.0e6;
    weather.durationYears = 2.0e6;
    weather.weatheringStrength = 0.35f;
    weather.erosionIterations = 1;
    weather.dependencies = {"folding"};
    GeologicalEvent river;
    river.id = "river";
    river.label = "River incision";
    river.type = GeologicalEventType::RiverIncision;
    river.startTimeYears = 6.0e6;
    river.durationYears = 2.0e6;
    river.erosionIterations = 1;
    river.hydraulicStrength = 0.7f;
    river.depositionStrength = 0.6f;
    river.dependencies = {"weathering"};
    GeologicalEvent sediment;
    sediment.id = "sediment";
    sediment.label = "Deposition";
    sediment.type = GeologicalEventType::Sedimentation;
    sediment.startTimeYears = 8.0e6;
    sediment.durationYears = 2.0e6;
    sediment.depositThicknessMeters = 20.0f;
    sediment.dependencies = {"river"};
    GeologicalEvent uplift2;
    uplift2.id = "uplift2";
    uplift2.label = "Late uplift";
    uplift2.type = GeologicalEventType::TectonicUplift;
    uplift2.startTimeYears = 10.0e6;
    uplift2.durationYears = 2.0e6;
    uplift2.verticalDisplacementMeters = 60.0f;
    uplift2.dependencies = {"sediment"};
    GeologicalEvent weather2;
    weather2.id = "weathering2";
    weather2.label = "Late weathering";
    weather2.type = GeologicalEventType::Weathering;
    weather2.startTimeYears = 12.0e6;
    weather2.durationYears = 4.0e6;
    weather2.weatheringStrength = 0.25f;
    weather2.erosionIterations = 1;
    weather2.dependencies = {"uplift2"};
    config.events = {uplift, fold, weather, river, sediment, uplift2,
                     weather2};
    config.sanitize();
    return config;
}

} // namespace

int main() {
    std::uint64_t scale = 1;
    if (const char* env = std::getenv("VULKAN_VALIDATION_SCALE")) {
        const long value = std::atol(env);
        if (value >= 1 && value <= 4) scale = static_cast<std::uint64_t>(value);
    }
    const std::uint64_t startRss = rssBytes();
    const auto t0 = Clock::now();
    bool ok = true;

    MemoryBudgetConfig config;
    const HostMemoryInfo host = readHostMemoryInfo();
    std::uint64_t cpuMb = 64ull * scale;
    if (const char* env = std::getenv("VULKAN_VALIDATION_CPU_BUDGET_MB")) {
        const long value = std::atol(env);
        if (value >= 8 && value <= 512) cpuMb = static_cast<std::uint64_t>(value);
    }
    cpuMb = std::min<std::uint64_t>(cpuMb, 512);
    if (host.availableReliable && host.availableBytes > 0) {
        // Never request more than 1/8 of currently available host RAM.
        const std::uint64_t capMb =
            std::max<std::uint64_t>(16, host.availableBytes / (8ull << 20));
        cpuMb = std::min(cpuMb, capMb);
    }
    config.cpuBudgetBytes = cpuMb * 1024ull * 1024ull;
    config.gpuBudgetBytes = 16ull * scale * 1024ull * 1024ull;
    config.safetyMarginFraction = 0.06;
    config.emergencyHeadroomFraction = 0.04;
    config.pressureUpdateIntervalMs = 0;
    config.defaultRegionBudgetBytes = 8ull * 1024ull * 1024ull * scale;
    config.subsystemBudgetBytes.fill(0);
    MemoryBudgetController controller(config);
    SyntheticCache vegetationCache("vegetation-cache", controller,
                                   MemorySubsystem::Vegetation);
    SyntheticCache worldCache("worldgen-cache", controller,
                              MemorySubsystem::WorldGeneration);
    AuthoritativeProvider authoritative;
    controller.registerReclaimProvider(&vegetationCache);
    controller.registerReclaimProvider(&worldCache);
    controller.registerReclaimProvider(&authoritative);
    std::printf("[validation] scale=%llu cpuBudgetMb=%llu gpuBudgetMb=%llu "
                "hostAvailableMiB=%llu\n",
                static_cast<unsigned long long>(scale),
                static_cast<unsigned long long>(cpuMb),
                static_cast<unsigned long long>(16 * scale),
                static_cast<unsigned long long>(
                    host.availableBytes / (1024ull * 1024ull)));

    // Phase 1: progressive single-octree growth + deduplication/latency.
    std::uint64_t peakReserved = 0;
    std::uint64_t peakAllocated = 0;
    {
        Octree tree(BoundingCube(glm::vec3(-10.0f), 20.0f), 4.0f, &controller);
        std::vector<double> latencies;
        const int stamps = static_cast<int>(40 * scale);
        stampBoxes(tree, stamps, 0.375f, 7.0f, 2.5f, &latencies);
        const auto snapshot = controller.snapshot();
        const auto stats = tree.memoryStats();
        peakReserved = std::max(peakReserved, stats.reservedBytes);
        peakAllocated = std::max(peakAllocated, snapshot.allocatedBytes);
        if (snapshot.cpuAllocatedBytes > config.cpuBudgetBytes) ok = false;
        const LatencyStats lat = latencyStats(latencies);
        std::printf(
            "[validation] mem_octree stamps=%d nodes=%llu cap=%llu "
            "payloads=%llu dedupSaved=%llu res=%llu used=%llu denied=%llu "
            "reduced=%llu latMin/P50/P95/Max=%.3f/%.3f/%.3f/%.3f ms "
            "totalMs=%.2f\n",
            stamps,
            static_cast<unsigned long long>(stats.nodeLive),
            static_cast<unsigned long long>(stats.nodeCapacity),
            static_cast<unsigned long long>(stats.payloadUnique),
            static_cast<unsigned long long>(stats.payloadSharedBytesSaved),
            static_cast<unsigned long long>(stats.reservedBytes),
            static_cast<unsigned long long>(stats.usedBytes),
            static_cast<unsigned long long>(stats.budgetDeniedCount),
            static_cast<unsigned long long>(tree.reducedApplyCount()),
            lat.minMs, lat.p50Ms, lat.p95Ms, lat.maxMs, msSince(t0));
    }
    if (controller.snapshot().cpuAllocatedBytes != 0) ok = false;

    // Phase 2: concurrent generation across shared-controller octrees.
    {
        const auto start = Clock::now();
        const int threads = std::min(8, static_cast<int>(4 * scale));
        const int perTree = std::min(24, static_cast<int>(6 * scale));
        std::atomic<int> failures{0};
        std::vector<std::thread> workers;
        for (int t = 0; t < threads; ++t) {
            workers.emplace_back([&, t]() {
                try {
                    Octree local(BoundingCube(glm::vec3(-4.0f), 8.0f), 2.0f,
                                 &controller);
                    stampBoxes(local, perTree + (t % 3), 0.75f, 2.1f, 0.75f);
                } catch (...) {
                    ++failures;
                }
            });
        }
        for (auto& worker : workers) worker.join();
        const auto snapshot = controller.snapshot();
        if (failures.load() != 0 || snapshot.cpuAllocatedBytes != 0 ||
            snapshot.cpuAllocatedBytes > config.cpuBudgetBytes)
            ok = false;
        std::printf(
            "[validation] mem_concurrent threads=%d perTree=%d failures=%d "
            "accountedAfter=%llu peak=%llu deferred=%llu failed=%llu ms=%.2f\n",
            threads, perTree, failures.load(),
            static_cast<unsigned long long>(snapshot.cpuAllocatedBytes),
            static_cast<unsigned long long>(snapshot.peakAllocatedBytes),
            static_cast<unsigned long long>(snapshot.admissionDeferred),
            static_cast<unsigned long long>(snapshot.admissionFailed),
            msSince(start));
    }

    // Phase 3: reconstructible cache eviction and deterministic repopulation.
    {
        const std::uint64_t usable = controller.effectiveCpuUsableBytes();
        const std::uint64_t half = (usable * 43ull) / 100ull;
        vegetationCache.populate(half);
        worldCache.populate(half);
        controller.updatePressure(true);
        MemoryAllocationRequest request;
        request.bytes = usable / 4ull;
        request.category = MemoryCategory::ReconstructibleDerived;
        request.subsystem = MemorySubsystem::Vegetation;
        request.deferrable = true;
        const auto evictStart = Clock::now();
        auto result = controller.admit(request);
        const double evictMs = msSince(evictStart);
        if (!result.admitted()) {
            result.reservation.cancel();
            ok = false;
        } else {
            result.reservation.commit(result.grantedBytes, result.grantedBytes);
        }
        const auto regenStart = Clock::now();
        const std::uint64_t regenBytes = usable / 32ull;
        worldCache.populate(regenBytes);
        const double regenMs = msSince(regenStart);
        const auto after = controller.snapshot();
        if (result.evictedBytes == 0 &&
            result.outcome != MemoryAllocationOutcome::EvictedReconstructible)
            ok = false;
        if (authoritative.calls != 0) ok = false;
        controller.accounting().recordDeallocation(
            result.grantedBytes, result.grantedBytes, result.grantedBytes,
            request.category, request.subsystem, kMemoryRegionGlobal);
        std::printf(
            "[validation] mem_cache evictedBytes=%llu outcome=%s evictMs=%.4f "
            "reclaimCalls=%llu authoritativeCalls=%d regenBytes=%llu "
            "regenMs=%.4f pressure=%s evictionCount=%llu totalEvicted=%llu\n",
            static_cast<unsigned long long>(result.evictedBytes),
            memoryAllocationOutcomeKey(result.outcome), evictMs,
            static_cast<unsigned long long>(vegetationCache.reclaimCalls),
            authoritative.calls,
            static_cast<unsigned long long>(regenBytes), regenMs,
            memoryPressureLevelKey(after.pressure),
            static_cast<unsigned long long>(after.evictionCount),
            static_cast<unsigned long long>(after.evictedBytes));
        const std::uint64_t drainedVeg = vegetationCache.drain();
        const std::uint64_t drainedWorld = worldCache.drain();
        if (drainedVeg + drainedWorld == 0) ok = false;
    }

    // Phase 4: region residency pressure with authoritative protection.
    {
        MemoryRegionResidency& regions = controller.regionResidency();
        const int count = static_cast<int>(64 * scale);
        for (int i = 0; i < count; ++i) {
            MemoryRegionResidency::RegionRecord record;
            char key[64];
            std::snprintf(key, sizeof(key), "stress-region-%d", i);
            record.id = memoryRegionIdFromKey(key);
            record.subsystem = MemorySubsystem::Streaming;
            record.category = i == 0 ? MemoryCategory::AuthoritativeWorld
                                     : MemoryCategory::ReconstructibleDerived;
            record.authoritative = i == 0;
            record.bytes = 128ull * 1024ull;
            record.cameraDistance = static_cast<float>(i) * 10.0f;
            regions.registerRegion(record, false);
            regions.recordLoaded(record.id, record.bytes);
            if (i == 0) regions.pin(record.id);
        }
        const auto evictStart = Clock::now();
        std::size_t evictedCount = 0;
        const std::uint64_t freed = regions.evictSafe(
            2ull * 1024ull * 1024ull * scale, MemorySubsystem::Other,
            static_cast<int>(8 * scale), &evictedCount);
        MemoryRegionResidency::RegionRecord pinned;
        const bool pinnedExists =
            regions.find(memoryRegionIdFromKey("stress-region-0"), pinned);
        if (pinnedExists) {
            regions.recordLoaded(pinned.id, pinned.bytes);
        }
        const auto reloaded = regions.find(memoryRegionIdFromKey("stress-region-1"),
                                           pinned);
        if (freed == 0 || !pinnedExists) ok = false;
        std::printf(
            "[validation] mem_regions regions=%d evicted=%zu freed=%llu "
            "evictMs=%.4f pinnedAuthoritativePreserved=%d "
            "excludedPinnedFromEvict=%d reloadedRecorded=%d\n",
            count, evictedCount, static_cast<unsigned long long>(freed),
            msSince(evictStart), pinnedExists ? 1 : 0,
            evictedCount == static_cast<std::size_t>(8 * scale) ? 1 : 0,
            reloaded ? 1 : 0);
    }

    // Phase 5: admission failure/deferral/reduced/evicted matrix + latency.
    {
        MemoryBudgetConfig tight = config;
        tight.cpuBudgetBytes = 64ull * 1024ull * 1024ull;
        tight.subsystemBudgetBytes.fill(0);
        tight.defaultRegionBudgetBytes = 0;
        MemoryBudgetController local(tight);
        std::uint64_t grantedBytes = 0;
        for (int i = 0; i < static_cast<int>(40 * scale); ++i) {
            MemoryAllocationRequest r;
            r.bytes = 512ull * 1024ull;
            r.category = MemoryCategory::Transient;
            r.subsystem = MemorySubsystem::Terrain;
            auto res = local.admit(r);
            if (!res.admitted()) break;
            res.reservation.commit(res.grantedBytes, res.grantedBytes);
            grantedBytes += res.grantedBytes;
        }
        MemoryAllocationRequest deferReq;
        deferReq.bytes = 64ull * 1024ull * 1024ull;
        deferReq.category = MemoryCategory::Transient;
        deferReq.subsystem = MemorySubsystem::Terrain;
        deferReq.deferrable = true;
        const auto deferred = local.admit(deferReq);
        deferReq.deferrable = false;
        const auto failed = local.admit(deferReq);
        MemoryAllocationRequest reduce;
        reduce.bytes = 70ull * 1024ull * 1024ull;
        reduce.minimumBytes = 1ull * 1024ull * 1024ull;
        reduce.category = MemoryCategory::AuthoritativeWorld;
        reduce.subsystem = MemorySubsystem::Octree;
        reduce.allowDetailReduction = true;
        reduce.authoritative = true;
        auto reduced = local.admit(reduce);
        if (reduced.admitted()) reduced.reservation.cancel();
        MemoryAllocationRequest zero;
        zero.bytes = 0;
        const auto zeroResult = local.admit(zero);
        // Cancellation must release the pending reservation cleanly.
        MemoryAllocationRequest cancelReq;
        cancelReq.bytes = 4ull * 1024ull * 1024ull;
        cancelReq.category = MemoryCategory::Transient;
        cancelReq.subsystem = MemorySubsystem::Terrain;
        auto pending = local.admit(cancelReq);
        if (pending.admitted()) pending.reservation.cancel();
        const auto afterCancel = local.snapshot();
        if (deferred.outcome != MemoryAllocationOutcome::Deferred ||
            failed.outcome != MemoryAllocationOutcome::Failed ||
            reduced.outcome != MemoryAllocationOutcome::ReducedDetail ||
            zeroResult.outcome != MemoryAllocationOutcome::Granted ||
            afterCancel.pendingAdmissionBytes != 0 ||
            afterCancel.admissionDeferred == 0 ||
            afterCancel.admissionFailed == 0 ||
            afterCancel.admissionReduced == 0)
            ok = false;
        std::printf(
            "[validation] mem_admission grantedBytes=%llu deferred=%llu "
            "failed=%llu reduced=%llu zero=%s cancelPendingAfter=%llu "
            "lastDiag='%s'\n",
            static_cast<unsigned long long>(grantedBytes),
            static_cast<unsigned long long>(afterCancel.admissionDeferred),
            static_cast<unsigned long long>(afterCancel.admissionFailed),
            static_cast<unsigned long long>(afterCancel.admissionReduced),
            memoryAllocationOutcomeKey(zeroResult.outcome),
            static_cast<unsigned long long>(afterCancel.pendingAdmissionBytes),
            afterCancel.lastDiagnostic.c_str());
    }

    // Phase 6: deterministic repeat of the same octree workload.
    {
        // Dedicated clean controller so earlier pressure phases cannot trim
        // the transient shape cache differently between the two repeats.
        MemoryBudgetController detController(config);
        auto build = [&](float& sampleSdf, std::uint64_t& reserved) {
            Octree tree(BoundingCube(glm::vec3(-10.0f), 20.0f), 4.0f,
                        &detController);
            const auto start = Clock::now();
            stampBoxes(tree, static_cast<int>(12 * scale), 0.375f, 7.0f, 2.5f);
            const double elapsed = msSince(start);
            sampleSdf = tree.getSdfAt(glm::vec3(0.0f, 0.0f, 0.0f));
            reserved = tree.memoryStats().reservedBytes;
            return elapsed;
        };
        float sdfA = 0.0f, sdfB = 0.0f;
        std::uint64_t resA = 0, resB = 0;
        const double msA = build(sdfA, resA);
        const double msB = build(sdfB, resB);
        if (resA != resB ||
            !(std::abs(sdfA - sdfB) < 1e-4f ||
              (std::isinf(sdfA) && std::isinf(sdfB))))
            ok = false;
        std::printf(
            "[validation] mem_determinism reservedA/B=%llu/%llu "
            "sampleSdfA/B=%.6f/%.6f msA/B=%.3f/%.3f\n",
            static_cast<unsigned long long>(resA),
            static_cast<unsigned long long>(resB), sdfA, sdfB, msA, msB);
    }

    // Phase 7: GPU resource lifetime accounting (deferred destruction).
    {
        GpuMemoryAccounting gpu;
        const std::uint64_t count = 1024ull * scale;
        for (std::uint64_t i = 0; i < count; ++i) {
            gpu.recordAllocation(i + 1, GpuResourceKind::Buffer,
                                 32ull * 1024ull);
            if (i % 5 == 0) gpu.markDeferredDestroy(i + 1, i / 5);
        }
        const auto pending = gpu.snapshot();
        const auto completeStart = Clock::now();
        for (std::uint64_t i = 0; i < count; i += 5)
            gpu.completeDeferredDestroy(i + 1);
        const double completeMs = msSince(completeStart);
        for (std::uint64_t i = 1; i <= count; ++i) {
            if ((i - 1) % 5 != 0) gpu.recordDeallocation(i);
        }
        const auto after = gpu.snapshot();
        if (after.trackedAllocatedBytes != 0 ||
            after.pendingDestructionBytes != 0 ||
            pending.pendingDestructionBytes == 0)
            ok = false;
        std::printf(
            "[validation] mem_gpu resources=%llu pendingBytes=%llu "
            "completeMs=%.4f trackedAfter=%llu\n",
            static_cast<unsigned long long>(count),
            static_cast<unsigned long long>(pending.pendingDestructionBytes),
            completeMs,
            static_cast<unsigned long long>(after.trackedAllocatedBytes));
    }

    controller.unregisterReclaimProvider(&vegetationCache);
    controller.unregisterReclaimProvider(&worldCache);
    controller.unregisterReclaimProvider(&authoritative);

    // Phase 8: geological evolution determinism + budget accounting.
    {
        MemoryBudgetConfig geoConfig = config;
        geoConfig.cpuBudgetBytes = std::min<std::uint64_t>(
            config.cpuBudgetBytes, 128ull * 1024ull * 1024ull);
        MemoryBudgetController geoController(geoConfig);
        auto terrain = std::make_shared<SyntheticSurface>();
        GeologicalTimelineConfig timeline = historyConfig();
        timeline.resolutionMeters = scale >= 2 ? 128.0f : 256.0f;
        const BoundingBox bounds(glm::vec3(-512.0f, -200.0f, -512.0f),
                                 glm::vec3(512.0f, 900.0f, 512.0f));
        GeologicalSimulationInputs inputs;
        GeologicalTimeMachine machine;
        machine.setMemoryBudgetController(&geoController);
        const auto start = Clock::now();
        bool geoOk = machine.initialize(timeline, terrain, bounds, inputs) &&
                     machine.simulate();
        const double simMs = msSince(start);
        const auto state = geoOk ? std::make_shared<GeologicalState>(
                                       machine.state())
                                 : nullptr;
        const auto peakGeo = geoController.snapshot();
        GeologicalTimeMachine second;
        second.setMemoryBudgetController(&geoController);
        bool secondOk = second.initialize(timeline, terrain, bounds, inputs) &&
                        second.simulate();
        const double diff =
            (state && secondOk)
                ? state->maxHeightDifference(second.state())
                : -1.0;
        if (!geoOk || !secondOk || diff > 1.0e-5 ||
            peakGeo.cpuAllocatedBytes > geoConfig.cpuBudgetBytes)
            ok = false;
        std::printf(
            "[validation] geo_evolution valid=%d simMs=%.2f determinismDiff=%.3g "
            "stateBytes=%zu layers=%zu events=%zu geoAllocatedPeak=%llu "
            "geoPressure=%s\n",
            (geoOk && secondOk) ? 1 : 0, simMs, diff,
            state ? state->memoryBytes() : 0,
            state ? state->layers().size() : 0,
            state ? state->eventRecords().size() : 0,
            static_cast<unsigned long long>(peakGeo.cpuAllocatedBytes),
            memoryPressureLevelKey(peakGeo.pressure));
    }
    if (controller.snapshot().cpuAllocatedBytes != 0) ok = false;

    // Phase 9: Task 29 timeline random access, checkpoints, branches,
    // regions, serialization and memory-budget compliance.
    {
        MemoryBudgetConfig tlBudget = config;
        tlBudget.cpuBudgetBytes = std::min<std::uint64_t>(
            config.cpuBudgetBytes, 128ull * 1024ull * 1024ull);
        MemoryBudgetController tlController(tlBudget);
        auto terrain = std::make_shared<SyntheticSurface>();
        const BoundingBox bounds(glm::vec3(-512.0f, -200.0f, -512.0f),
                                 glm::vec3(512.0f, 900.0f, 512.0f));
        GeologicalTimelineConfig timelineConfig = historyConfig();
        timelineConfig.resolutionMeters = scale >= 2 ? 128.0f : 256.0f;
        GeologicalSimulationInputs inputs;
        GeologicalHistoryTimeline timeline;
        timeline.setMemoryBudgetController(&tlController);
        std::string error;
        const auto initStart = Clock::now();
        bool initOk = timeline.initialize(timelineConfig, terrain, bounds,
                                          inputs, &error);
        const double initMs = msSince(initStart);
        if (!initOk) ok = false;
        const auto timeAt = [&](double fraction) {
            return GeologicalTimePoint::fromYears(
                timelineConfig.durationYears() * fraction);
        };
        std::vector<double> evalLatencies;
        std::size_t checkpointHits = 0;
        // Forward/backward random access across the history.
        const int evalCount = std::min(24, static_cast<int>(8 * scale));
        double maxRandomDiff = 0.0;
        for (int i = 0; i < evalCount; ++i) {
            const double t =
                static_cast<double>(i) / std::max(1, evalCount - 1);
            const double fraction =
                (i % 2 == 0) ? (0.05 + 0.70 * t) : (0.75 - 0.70 * t);
            const auto start = Clock::now();
            auto res = timeline.evaluateAt("main", timeAt(fraction));
            evalLatencies.push_back(msSince(start));
            if (!res.valid) ok = false;
            if (res.fromCheckpoint) ++checkpointHits;
        }
        // Create resumable checkpoints at a mid boundary and compare replay.
        auto boundaryTime = timeAt(0.4);
        timeline.evaluateAt("main", boundaryTime);
        timeline.createCheckpoint("main", "stress-cp");
        const auto cpStart = Clock::now();
        auto cpEval = timeline.evaluateAt("main", timeAt(1.0));
        const double cpMs = msSince(cpStart);
        const auto scratchStart = Clock::now();
        GeologicalHistoryTimeline scratch;
        scratch.setMemoryBudgetController(&tlController);
        scratch.initialize(timelineConfig, terrain, bounds, inputs, &error);
        auto scratchEval = scratch.evaluateAt("main", timeAt(1.0));
        const double scratchMs = msSince(scratchStart);
        if (cpEval.state && scratchEval.state)
            maxRandomDiff =
                cpEval.state->maxHeightDifference(*scratchEval.state);
        // Repeated timestamp evaluation.
        const auto repeatStart = Clock::now();
        auto repA = timeline.evaluateAt("main", timeAt(0.75));
        auto repB = timeline.evaluateAt("main", timeAt(0.75));
        const double repeatMs = msSince(repeatStart);
        const double repeatDiff =
            (repA.state && repB.state)
                ? repA.state->maxHeightDifference(*repB.state)
                : -1.0;
        // Branching with shared prefix memory and independent evaluation.
        std::string eventId = timeline.events("main").front().id;
        const std::uint64_t memBeforeBranch = timeline.memoryUsageBytes();
        std::size_t branchCount = 0;
        const int branches = static_cast<int>(4 * scale);
        for (int b = 0; b < branches; ++b) {
            const std::string id = "b" + std::to_string(b);
            if (timeline.createBranch(id, "main", GeologicalTimePoint())) {
                ++branchCount;
                timeline.setEventIntensity(id, eventId, 0.5f);
                auto alt = timeline.evaluateAt(id, timeAt(1.0));
                if (!alt.valid) ok = false;
                timeline.deleteBranch(id);
            }
        }
        const std::uint64_t memAfterBranch = timeline.memoryUsageBytes();
        // Region profiles/cache.
        const BoundingBox region(glm::vec3(-128.0f, -200.0f, -128.0f),
                                 glm::vec3(128.0f, 900.0f, 128.0f));
        auto profileA = timeline.regionProfileAt("main", timeAt(0.5), region);
        const std::size_t cacheCount = timeline.regionHistoryCount();
        auto profileB = timeline.regionProfileAt("main", timeAt(0.5), region);
        // Serialization round-trip.
        const auto serializeStart = Clock::now();
        const geojson::Value document = timeline.serializeHistory();
        GeologicalHistoryTimeline restored;
        restored.setMemoryBudgetController(&tlController);
        const bool restoredOk =
            restored.restoreHistory(document, terrain, bounds, inputs, &error);
        auto restoredEval = restoredOk
                                ? restored.evaluateAt("main", timeAt(1.0))
                                : GeologicalHistoryTimeline::EvaluationResult{};
        const double serializeMs = msSince(serializeStart);
        const double restoreDiff =
            (cpEval.state && restoredEval.state)
                ? cpEval.state->maxHeightDifference(*restoredEval.state)
                : -1.0;
        const auto tlSnapshot = tlController.snapshot();
        if (!cpEval.valid || !scratchEval.valid || cpEval.state == nullptr ||
            maxRandomDiff > 1.0e-5 || repeatDiff > 1.0e-5 ||
            branchCount != static_cast<std::size_t>(branches) ||
            memAfterBranch > memBeforeBranch + 64ull * 1024ull ||
            timeline.regionHistoryCount() != cacheCount ||
            !restoredOk || restoreDiff > 1.0e-5 ||
            tlSnapshot.cpuAllocatedBytes > tlBudget.cpuBudgetBytes)
            ok = false;
        const LatencyStats lat = latencyStats(evalLatencies);
        std::printf(
            "[validation] timeline initMs=%.2f evals=%d evalLatMin/P50/P95/Max=%.3f/%.3f/%.3f/%.3f ms "
            "checkpointReplay=%zu/%zu checkpointMs=%.3f scratchMs=%.3f "
            "checkpointVsScratchDiff=%.3g repeatedDiff=%.3g repeatMs=%.3f "
            "branches=%zu memBefore/After=%llu/%llu regionCache=%zu "
            "profileReused=%d serializeMs=%.3f restoreDiff=%.3g "
            "historyUsage=%zu checkpointBytes=%zu regionCacheBytes=%zu "
            "storageBytes=%zu geologyAllocated=%llu geologyPressure=%s\n",
            initMs, evalCount, lat.minMs, lat.p50Ms, lat.p95Ms, lat.maxMs,
            cpEval.replayedEvents, cpEval.totalEvents, cpMs, scratchMs,
            maxRandomDiff, repeatDiff, repeatMs, branchCount,
            static_cast<unsigned long long>(memBeforeBranch),
            static_cast<unsigned long long>(memAfterBranch), cacheCount,
            profileA && profileB && profileA.get() == profileB.get() ? 1 : 0,
            serializeMs, restoreDiff, timeline.memoryUsageBytes(),
            timeline.checkpointMemoryBytes(), timeline.regionCacheMemoryBytes(),
            timeline.historyStorageBytes(),
            static_cast<unsigned long long>(tlSnapshot.cpuAllocatedBytes),
            memoryPressureLevelKey(tlSnapshot.pressure));
    }
    if (controller.snapshot().cpuAllocatedBytes != 0) ok = false;

    const auto finalSnapshot = controller.snapshot();
    const double totalMs = msSince(t0);
    std::printf(
        "[validation] summary ok=%d scale=%llu totalMs=%.2f startRss=%llu "
        "endRss=%llu peakRss=%llu peakAllocated=%llu peakReserved=%llu "
        "peakUsed=%llu evictionCount=%llu evictedBytes=%llu "
        "subsystems=%zu regions=%zu caches=%zu\n",
        ok ? 1 : 0, static_cast<unsigned long long>(scale), totalMs,
        static_cast<unsigned long long>(startRss),
        static_cast<unsigned long long>(rssBytes()),
        static_cast<unsigned long long>(peakRssBytes()),
        static_cast<unsigned long long>(finalSnapshot.peakAllocatedBytes),
        static_cast<unsigned long long>(peakReserved),
        static_cast<unsigned long long>(finalSnapshot.peakUsedBytes),
        static_cast<unsigned long long>(finalSnapshot.evictionCount),
        static_cast<unsigned long long>(finalSnapshot.evictedBytes),
        finalSnapshot.subsystems.size(), finalSnapshot.regions.size(),
        finalSnapshot.caches.size());
    return ok ? 0 : 1;
}
