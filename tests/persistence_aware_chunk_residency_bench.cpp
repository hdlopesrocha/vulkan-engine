// Reproducible CPU-only integration benchmark for Phase 4 persistence-aware
// chunk residency. Measures save/page-out/page-in, fragmentation/shared-slab
// accounting, worker scaling, failure/retry, page-in rollback, payload
// final-release reclamation and process RSS separately from allocator/region
// accounting.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#if defined(__unix__) || defined(__APPLE__)
#include <unistd.h>
#endif

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/math/geometry/Vertex.hpp"
#include "src/core/memory/MemoryBudgetConfig.hpp"
#include "src/core/memory/MemoryBudgetController.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeNodePayload.hpp"
#include "src/geometry/octree/OctreeNodePayloadPool.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/octree/residency/ChunkExternalConsumerGate.hpp"
#include "src/geometry/octree/residency/ChunkResidencyManager.hpp"
#include "src/geometry/octree/residency/ChunkSnapshotBuilder.hpp"
#include "src/geometry/sdf/core/SDF.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"

namespace {

using Clock = std::chrono::steady_clock;

double msSince(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start)
        .count();
}

std::int64_t readRssBytes() {
#if defined(__unix__) || defined(__APPLE__)
    std::ifstream in("/proc/self/statm");
    long total = 0;
    long resident = 0;
    if (in >> total >> resident) {
        (void)total;
        long page = ::sysconf(_SC_PAGESIZE);
        if (page <= 0) page = 4096;
        return static_cast<std::int64_t>(resident) *
               static_cast<std::int64_t>(page);
    }
#endif
    return -1;
}

MemoryBudgetConfig budgetConfig(std::uint64_t bytes,
                                double elevated = 0.75,
                                double high = 0.88,
                                double critical = 0.96) {
    MemoryBudgetConfig config;
    config.cpuBudgetBytes = bytes;
    config.gpuBudgetBytes = 0;
    config.totalEngineBudgetBytes = 0;
    config.safetyMarginFraction = 0.0;
    config.emergencyHeadroomFraction = 0.0;
    config.emergencyHeadroomBytes = 0;
    config.elevatedThreshold = elevated;
    config.highThreshold = high;
    config.criticalThreshold = critical;
    config.hysteresisFraction = 0.05;
    config.recoveryHoldSamples = 1;
    config.pressureUpdateIntervalMs = 0;
    config.elevatedBackgroundScale = 0.65;
    config.highDetailScale = 0.5;
    config.highBackgroundScale = 0.25;
    config.criticalDetailScale = 0.125;
    config.defaultRegionBudgetBytes = 0;
    config.subsystemBudgetBytes.fill(0);
    return config;
}

class AllowGate : public ChunkExternalConsumerGate {
public:
    bool acknowledgeQuiescent(const ChunkKey&, std::uint64_t,
                              std::string*) override {
        return true;
    }
};

void applyBox(Octree& tree, const glm::vec3& center, float half,
              float minSize, int brush) {
    const Simplifier simplifier(0.0f);
    const TriplanarMappingPainter painter;
    Octree::OctreeNodeDataHandler update = [](const OctreeNodeData&) {};
    Octree::OctreeNodeDataHandler remove = [](const OctreeNodeData&) {};
    const Transformation model(
        BoundingBox(center - glm::vec3(half), center + glm::vec3(half)),
        0.0f, 0.0f, 0.0f);
    const BoxDistanceFunction function(model, 0.0f);
    tree.apply(AddSignedDistanceOperation(), function, SimpleBrush(brush),
               painter, minSize, simplifier, update, remove);
}

ChunkKey keyFor(std::uint64_t hash, std::int32_t x, std::int32_t y,
                std::int32_t z) {
    ChunkKey key;
    key.worldIdHash = hash;
    key.layerId = 1u;
    key.gridX = x;
    key.gridY = y;
    key.gridZ = z;
    key.chunkLevel = 0u;
    return key;
}

struct BenchmarkFixture {
    std::filesystem::path root;
    ChunkStoreManifest manifest;
    ChunkStoreFaults faults;
    std::shared_ptr<ChunkStore> store;
    MemoryBudgetController controller;
    std::shared_ptr<Octree> tree;
    ChunkResidencyConfig config;
    std::unique_ptr<ChunkResidencyManager> manager;
    AllowGate gate;
    std::uint64_t worldHash = 0;
    std::vector<ChunkKey> keys;

    BenchmarkFixture(const std::filesystem::path& dir,
                     std::uint32_t saveWorkers, std::uint32_t loadWorkers,
                     bool withFaults, bool syncIo,
                     std::uint64_t budget = 128ull * 1024ull * 1024ull)
        : root(dir), controller(budgetConfig(budget)) {
        std::filesystem::remove_all(root);
        std::filesystem::create_directories(root);
        ChunkStoreManifest::Spec spec;
        spec.worldId = "persistence-residency-benchmark-world";
        spec.worldIdHash = ChunkStoreManifest::hashWorldId(spec.worldId);
        spec.latticeOrigin = glm::vec3(0.0f);
        spec.chunkSize = 8.0f;
        spec.hierarchyPolicy = ChunkStoreManifest::HierarchyPolicy::FixedChunkCell;
        spec.rootMin = glm::vec3(0.0f);
        spec.rootLength = 32.0f;
        spec.layers = {{1u, "Terrain", 0u}};
        manifest = ChunkStoreManifest::create(spec);
        worldHash = spec.worldIdHash;
        std::unique_ptr<ChunkStore> unique;
        ChunkStore::create(root.string(), manifest, unique,
                           withFaults ? &faults : nullptr);
        store = std::shared_ptr<ChunkStore>(std::move(unique));
        tree = std::make_shared<Octree>(BoundingCube(glm::vec3(0.0f), 32.0f),
                                        8.0f, &controller);
        config.enabled = true;
        config.store = store;
        config.pager.saveWorkers = saveWorkers;
        config.pager.loadWorkers = loadWorkers;
        config.pager.syncFile = syncIo;
        config.pager.syncDirectory = syncIo;
        config.pager.codec.maxSnapshotBytes = 1ull << 20;
        config.pager.codec.maxUncompressedBytes = 1ull << 20;
        config.pager.codec.maxStoredBytes = 2ull << 20;
        config.pager.maxSaveScratchBytes = 8ull << 20;
        config.pager.maxLoadScratchBytes = 8ull << 20;
        manager = std::make_unique<ChunkResidencyManager>(store, &controller,
                                                          config);
        manager->init();
        manager->setExternalConsumerGate(&gate);
    }

    ~BenchmarkFixture() {
        if (manager) manager->shutdown();
        manager.reset();
        tree.reset();
        store.reset();
    }

    bool waitFor(const std::function<bool()>& predicate, int timeoutMs = 30000) {
        const auto start = Clock::now();
        while (std::chrono::duration<double, std::milli>(Clock::now() - start)
                   .count() < timeoutMs) {
            (void)manager->processCompletions();
            if (predicate()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return predicate();
    }

    void buildChunks(int columns, int rows, float half, float minSize) {
        int index = 0;
        for (int y = 0; y < rows; ++y) {
            for (int x = 0; x < columns; ++x) {
                const glm::vec3 center(4.0f + 8.0f * static_cast<float>(x),
                                       4.0f + 8.0f * static_cast<float>(y),
                                       4.0f);
                applyBox(*tree, center, half, minSize, 1 + (index % 7));
                keys.push_back(keyFor(worldHash, x, y, 0));
                ++index;
            }
        }
    }

    bool registerAll() {
        bool ok = true;
        for (const ChunkKey& key : keys) {
            ok = manager->registerChunk(key, tree).success && ok;
        }
        return ok;
    }
};

struct MainScenarioResult {
    int chunks = 0;
    std::uint64_t residentBefore = 0;
    std::uint64_t reservedBeforePageOut = 0;
    std::uint64_t reservedAfterPageOut = 0;
    std::uint64_t allocatorReleased = 0;
    std::uint64_t payloadReleased = 0;
    std::uint64_t logicalRemoved = 0;
    std::uint64_t logicalResidentAfter = 0;
    std::uint64_t pagedOutCount = 0;
    std::uint64_t pageInCount = 0;
    double buildMs = 0.0;
    double saveMs = 0.0;
    double pageOutMs = 0.0;
    double pageInMs = 0.0;
    std::int64_t rssBeforePageOut = -1;
    std::int64_t rssAfterPageOut = -1;
    std::int64_t rssAfterPageIn = -1;
    std::uint64_t transientPeakReserved = 0;
    std::uint64_t saveFailed = 0;
    std::uint64_t pageOutRefusals = 0;
};

MainScenarioResult runMainScenario(const std::filesystem::path& dir) {
    MainScenarioResult result;
    BenchmarkFixture f(dir / "main", 2, 2, false, true);
    const auto buildStart = Clock::now();
    f.buildChunks(4, 2, 1.5f, 0.5f);
    result.buildMs = msSince(buildStart);
    result.chunks = static_cast<int>(f.keys.size());
    (void)f.registerAll();
    result.residentBefore = f.manager->diagnostics().logicalResidentBytes;

    // Save all chunks, then page out the distant half (even index) and page
    // them back in while the sibling half stays active.
    const auto saveStart = Clock::now();
    for (const ChunkKey& key : f.keys)
        (void)f.manager->requestSave(key, ChunkPriority::High);
    f.waitFor([&] {
        for (const ChunkKey& key : f.keys) {
            ChunkResidencyRecord r;
            if (!f.manager->record(key, r) ||
                r.durability != ChunkDurabilityState::CleanPersisted ||
                r.dirty)
                return false;
        }
        return true;
    });
    result.saveMs = msSince(saveStart);
    result.saveFailed = f.manager->diagnostics().savesFailed;

    std::vector<ChunkKey> distant;
    for (std::size_t i = 0; i < f.keys.size(); i += 2) {
        f.manager->touch(f.keys[i], 100.0f + static_cast<float>(i));
        distant.push_back(f.keys[i]);
    }
    for (std::size_t i = 1; i < f.keys.size(); i += 2)
        f.manager->touch(f.keys[i], 2.0f);

    f.controller.setSubsystemBudget(MemorySubsystem::Octree, 0);
    result.rssBeforePageOut = readRssBytes();
    const auto pageOutStart = Clock::now();
    for (const ChunkKey& key : distant) {
        if (f.manager->pageOut(key).success) ++result.pagedOutCount;
    }
    result.pageOutMs = msSince(pageOutStart);
    result.rssAfterPageOut = readRssBytes();
    const OctreeMemoryStats statsAfter =
        f.tree->memoryStats();
    const ChunkResidencyDiagnostics diagAfterPageOut =
        f.manager->diagnostics();
    result.reservedBeforePageOut =
        diagAfterPageOut.totalAllocatorBytesReleased +
        statsAfter.reservedBytes;
    result.reservedAfterPageOut = statsAfter.reservedBytes;
    result.allocatorReleased =
        diagAfterPageOut.totalAllocatorBytesReleased;
    result.payloadReleased = diagAfterPageOut.totalPayloadBytesReleased;
    result.logicalRemoved = diagAfterPageOut.totalLogicalBytesRemoved;
    result.logicalResidentAfter = diagAfterPageOut.logicalResidentBytes;
    result.transientPeakReserved =
        f.manager->pager().diagnostics().peakSaveReservedBytes;

    const auto pageInStart = Clock::now();
    for (const ChunkKey& key : distant)
        (void)f.manager->requestPageIn(key, ChunkPriority::High);
    f.waitFor([&] {
        for (const ChunkKey& key : distant) {
            ChunkResidencyRecord r;
            if (!f.manager->record(key, r) ||
                r.residency != ChunkResidencyState::Resident)
                return false;
        }
        return true;
    });
    result.pageInMs = msSince(pageInStart);
    result.rssAfterPageIn = readRssBytes();
    result.pageInCount = f.manager->diagnostics().pageInSuccesses;
    const ChunkResidencyDiagnostics finalDiag = f.manager->diagnostics();
    result.pageOutRefusals = 0;
    for (std::uint64_t count : finalDiag.pageOutRefusalsByReason)
        result.pageOutRefusals += count;
    return result;
}

struct ScalingRow {
    std::uint32_t workers = 1;
    double saveMs = 0.0;
    double loadMs = 0.0;
    std::uint64_t peakSaveScratch = 0;
    std::uint64_t peakLoadScratch = 0;
};

ScalingRow runScalingRow(const std::filesystem::path& dir,
                         std::uint32_t workers) {
    ScalingRow row;
    row.workers = workers;
    BenchmarkFixture f(dir / ("scale-" + std::to_string(workers)), workers,
                       workers, false, false);
    f.buildChunks(4, 2, 1.2f, 0.5f);
    f.registerAll();
    const auto saveStart = Clock::now();
    for (const ChunkKey& key : f.keys)
        (void)f.manager->requestSave(key, ChunkPriority::High);
    f.waitFor([&] {
        for (const ChunkKey& key : f.keys) {
            ChunkResidencyRecord r;
            if (!f.manager->record(key, r) ||
                r.durability != ChunkDurabilityState::CleanPersisted)
                return false;
        }
        return true;
    });
    row.saveMs = msSince(saveStart);
    row.peakSaveScratch =
        f.manager->pager().diagnostics().peakSaveReservedBytes;
    for (const ChunkKey& key : f.keys)
        (void)f.manager->pageOut(key);
    const auto loadStart = Clock::now();
    for (const ChunkKey& key : f.keys)
        (void)f.manager->requestPageIn(key, ChunkPriority::High);
    f.waitFor([&] {
        for (const ChunkKey& key : f.keys) {
            ChunkResidencyRecord r;
            if (!f.manager->record(key, r) ||
                r.residency != ChunkResidencyState::Resident)
                return false;
        }
        return true;
    });
    row.loadMs = msSince(loadStart);
    row.peakLoadScratch =
        f.manager->pager().diagnostics().peakLoadReservedBytes;
    return row;
}


struct AlignedResult {
    std::uint64_t reservedBefore = 0;
    std::uint64_t reservedAfter = 0;
    std::uint64_t allocatorReleased = 0;
    std::uint64_t payloadReleased = 0;
    std::uint64_t logicalRemoved = 0;
    std::uint64_t logicalBefore = 0;
    double pageOutMs = 0.0;
    double pageInMs = 0.0;
    std::int64_t rssBefore = -1;
    std::int64_t rssAfterPageOut = -1;
    std::int64_t rssAfterPageIn = -1;
    std::uint64_t nodeLiveBefore = 0;
    std::uint64_t nodeLiveAfter = 0;
};

AlignedResult runAlignedScenario(const std::filesystem::path& dir) {
    AlignedResult result;
    BenchmarkFixture f(dir / "aligned", 1, 1, false, false);
    applyBox(*f.tree, glm::vec3(4.0f, 4.0f, 4.0f), 2.5f, 0.25f, 1);
    f.keys.push_back(keyFor(f.worldHash, 0, 0, 0));
    f.registerAll();
    (void)f.manager->requestSave(f.keys[0]);
    f.waitFor([&] {
        ChunkResidencyRecord r;
        return f.manager->record(f.keys[0], r) &&
               r.durability == ChunkDurabilityState::CleanPersisted;
    });
    result.logicalBefore = f.manager->diagnostics().logicalResidentBytes;
    const OctreeMemoryStats beforeStats = f.tree->memoryStats();
    result.reservedBefore = beforeStats.reservedBytes;
    result.nodeLiveBefore = beforeStats.nodeLive;
    result.rssBefore = readRssBytes();
    const auto pageOutStart = Clock::now();
    const bool out = f.manager->pageOut(f.keys[0]).success;
    result.pageOutMs = msSince(pageOutStart);
    const OctreeMemoryStats afterStats = f.tree->memoryStats();
    result.reservedAfter = afterStats.reservedBytes;
    result.nodeLiveAfter = afterStats.nodeLive;
    result.rssAfterPageOut = readRssBytes();
    const ChunkResidencyDiagnostics diag = f.manager->diagnostics();
    result.allocatorReleased = diag.totalAllocatorBytesReleased;
    result.payloadReleased = diag.totalPayloadBytesReleased;
    result.logicalRemoved = diag.totalLogicalBytesRemoved;
    (void)out;
    const auto pageInStart = Clock::now();
    (void)f.manager->requestPageIn(f.keys[0], ChunkPriority::High);
    f.waitFor([&] {
        ChunkResidencyRecord r;
        return f.manager->record(f.keys[0], r) &&
               r.residency == ChunkResidencyState::Resident;
    });
    result.pageInMs = msSince(pageInStart);
    result.rssAfterPageIn = readRssBytes();
    return result;
}

struct FailureRetryResult {
    double failedSaveMs = 0.0;
    double retrySaveMs = 0.0;
    std::uint64_t failedCount = 0;
    std::uint64_t finalResident = 0;
};

FailureRetryResult runFailureRetry(const std::filesystem::path& dir) {
    FailureRetryResult result;
    BenchmarkFixture f(dir / "failure", 1, 1, true, false);
    f.buildChunks(1, 1, 1.5f, 0.5f);
    f.registerAll();
    f.faults.failWrite = true;
    const auto failStart = Clock::now();
    (void)f.manager->requestSave(f.keys[0]);
    f.waitFor([&] {
        ChunkResidencyRecord r;
        return f.manager->record(f.keys[0], r) && !r.saveInFlight &&
               !r.lastSaveError.ok();
    });
    result.failedSaveMs = msSince(failStart);
    result.failedCount = f.manager->diagnostics().savesFailed;
    f.faults.failWrite = false;
    const auto retryStart = Clock::now();
    (void)f.manager->requestSave(f.keys[0]);
    f.waitFor([&] {
        ChunkResidencyRecord r;
        return f.manager->record(f.keys[0], r) &&
               r.durability == ChunkDurabilityState::CleanPersisted;
    });
    result.retrySaveMs = msSince(retryStart);
    result.finalResident = f.manager->diagnostics().residentChunks;
    return result;
}

struct RollbackResult {
    double rollbackMs = 0.0;
    double retryMs = 0.0;
    std::uint64_t allocatorBytesReleased = 0;
    std::uint64_t finalResident = 0;
};

RollbackResult runPageInRollback(const std::filesystem::path& dir) {
    RollbackResult result;
    BenchmarkFixture f(dir / "rollback", 1, 1, false, false);
    applyBox(*f.tree, glm::vec3(4.0f, 4.0f, 4.0f), 2.5f, 0.25f, 1);
    f.keys.push_back(keyFor(f.worldHash, 0, 0, 0));
    f.registerAll();
    (void)f.manager->requestSave(f.keys[0]);
    f.waitFor([&] {
        ChunkResidencyRecord r;
        return f.manager->record(f.keys[0], r) &&
               r.durability == ChunkDurabilityState::CleanPersisted;
    });
    (void)f.manager->pageOut(f.keys[0]);
    const std::uint64_t octreeAllocated =
        f.controller.snapshot()
            .subsystems[static_cast<std::size_t>(MemorySubsystem::Octree)]
            .usage.allocatedBytes;
    f.controller.setSubsystemBudget(MemorySubsystem::Octree, octreeAllocated);
    const auto rollbackStart = Clock::now();
    (void)f.manager->requestPageIn(f.keys[0], ChunkPriority::High);
    f.waitFor([&] {
        ChunkResidencyRecord r;
        return f.manager->record(f.keys[0], r) &&
               r.residency == ChunkResidencyState::PagedOut &&
               !r.loadInFlight && !r.lastLoadError.ok();
    });
    result.rollbackMs = msSince(rollbackStart);
    result.allocatorBytesReleased =
        f.manager->diagnostics().totalAllocatorBytesReleased;
    f.controller.setSubsystemBudget(MemorySubsystem::Octree, 0);
    const auto retryStart = Clock::now();
    (void)f.manager->requestPageIn(f.keys[0], ChunkPriority::High);
    f.waitFor([&] {
        ChunkResidencyRecord r;
        return f.manager->record(f.keys[0], r) &&
               r.residency == ChunkResidencyState::Resident;
    });
    result.retryMs = msSince(retryStart);
    result.finalResident = f.manager->diagnostics().residentChunks;
    return result;
}

struct PayloadReclaimRow {
    int slabs = 0;
    int entries = 0;
    double releaseMs = 0.0;
    std::uint64_t reclaimedSlabs = 0;
    std::uint64_t reclaimedBytes = 0;
};

std::vector<PayloadReclaimRow> runPayloadReclamation(
    const std::filesystem::path& dir) {
    (void)dir;
    std::vector<PayloadReclaimRow> rows;
    for (int slabs : {8, 16, 32, 64}) {
        OctreeNodePayloadPool pool;
        const int count = slabs * 256;
        std::vector<const OctreeNodePayload*> entries;
        entries.reserve(static_cast<std::size_t>(count));
        for (int i = 0; i < count; ++i) {
            OctreeNodePayload value;
            value.brushIndex = i;
            value.textureType = i % 7;
            value.data = glm::vec2(static_cast<float>(i) * 0.001f, 0.25f);
            for (int j = 0; j < 8; ++j)
                value.sdf[j] = static_cast<float>(i) * 0.01f +
                               static_cast<float>(j);
            entries.push_back(pool.intern(value));
        }
        const OctreeNodePayloadPoolStats before = pool.stats();
        const auto start = Clock::now();
        for (int i = 0; i < count; ++i)
            pool.release(entries[static_cast<std::size_t>(i)]);
        const double releaseMs = msSince(start);
        const OctreeNodePayloadPoolStats after = pool.stats();
        PayloadReclaimRow row;
        row.slabs = slabs;
        row.entries = count;
        row.releaseMs = releaseMs;
        row.reclaimedSlabs = after.reclaimedSlabs;
        row.reclaimedBytes = after.bytesReclaimed;
        (void)before;
        rows.push_back(row);
    }
    return rows;
}

} // namespace

int main(int argc, char** argv) {
    const std::filesystem::path outputDir =
        argc > 1 ? argv[1] : "logs/persistence-aware-chunk-residency";
    std::filesystem::create_directories(outputDir);
    const std::int64_t rssStart = readRssBytes();

    const MainScenarioResult main = runMainScenario(outputDir / "store");
    const AlignedResult aligned = runAlignedScenario(outputDir / "store");
    std::vector<ScalingRow> scaling;
    for (std::uint32_t workers : {1u, 2u, 4u})
        scaling.push_back(runScalingRow(outputDir / "store", workers));
    const FailureRetryResult failure = runFailureRetry(outputDir / "store");
    const RollbackResult rollback = runPageInRollback(outputDir / "store");
    const std::vector<PayloadReclaimRow> payload =
        runPayloadReclamation(outputDir / "store");
    const std::int64_t rssEnd = readRssBytes();

    std::printf("persistence-aware chunk residency benchmark\n");
    std::printf("main chunks=%d build_ms=%.3f save_ms=%.3f pageout_ms=%.3f "
                "pagein_ms=%.3f saved=%d pagedout=%llu pagein=%llu\n",
                main.chunks, main.buildMs, main.saveMs, main.pageOutMs,
                main.pageInMs, main.chunks - static_cast<int>(main.saveFailed),
                static_cast<unsigned long long>(main.pagedOutCount),
                static_cast<unsigned long long>(main.pageInCount));
    std::printf("accounting reserved_before=%llu reserved_after_pageout=%llu "
                "allocator_released=%llu payload_released=%llu "
                "logical_removed=%llu logical_resident_after=%llu "
                "peak_save_scratch=%llu refusals=%llu\n",
                static_cast<unsigned long long>(main.reservedBeforePageOut),
                static_cast<unsigned long long>(main.reservedAfterPageOut),
                static_cast<unsigned long long>(main.allocatorReleased),
                static_cast<unsigned long long>(main.payloadReleased),
                static_cast<unsigned long long>(main.logicalRemoved),
                static_cast<unsigned long long>(main.logicalResidentAfter),
                static_cast<unsigned long long>(main.transientPeakReserved),
                static_cast<unsigned long long>(main.pageOutRefusals));
    std::printf("aligned reserved_before=%llu reserved_after=%llu "
                "allocator_released=%llu payload_released=%llu "
                "logical_before=%llu logical_removed=%llu nodes=%llu->%llu "
                "pageout_ms=%.3f pagein_ms=%.3f rss=%lld->%lld->%lld\n",
                static_cast<unsigned long long>(aligned.reservedBefore),
                static_cast<unsigned long long>(aligned.reservedAfter),
                static_cast<unsigned long long>(aligned.allocatorReleased),
                static_cast<unsigned long long>(aligned.payloadReleased),
                static_cast<unsigned long long>(aligned.logicalBefore),
                static_cast<unsigned long long>(aligned.logicalRemoved),
                static_cast<unsigned long long>(aligned.nodeLiveBefore),
                static_cast<unsigned long long>(aligned.nodeLiveAfter),
                aligned.pageOutMs, aligned.pageInMs,
                static_cast<long long>(aligned.rssBefore),
                static_cast<long long>(aligned.rssAfterPageOut),
                static_cast<long long>(aligned.rssAfterPageIn));
    std::printf("rss start=%lld before_pageout=%lld after_pageout=%lld "
                "after_pagein=%lld end=%lld\n",
                static_cast<long long>(rssStart),
                static_cast<long long>(main.rssBeforePageOut),
                static_cast<long long>(main.rssAfterPageOut),
                static_cast<long long>(main.rssAfterPageIn),
                static_cast<long long>(rssEnd));
    for (const ScalingRow& row : scaling) {
        std::printf("scaling workers=%u save_ms=%.3f load_ms=%.3f "
                    "peak_save_scratch=%llu peak_load_scratch=%llu\n",
                    row.workers, row.saveMs, row.loadMs,
                    static_cast<unsigned long long>(row.peakSaveScratch),
                    static_cast<unsigned long long>(row.peakLoadScratch));
    }
    std::printf("failure failed_ms=%.3f retry_ms=%.3f failed=%llu "
                "resident=%llu\n",
                failure.failedSaveMs, failure.retrySaveMs,
                static_cast<unsigned long long>(failure.failedCount),
                static_cast<unsigned long long>(failure.finalResident));
    std::printf("rollback rollback_ms=%.3f retry_ms=%.3f "
                "allocator_released=%llu resident=%llu\n",
                rollback.rollbackMs, rollback.retryMs,
                static_cast<unsigned long long>(rollback.allocatorBytesReleased),
                static_cast<unsigned long long>(rollback.finalResident));
    for (const PayloadReclaimRow& row : payload) {
        std::printf("payload_reclaim slabs=%d entries=%d release_ms=%.3f "
                    "reclaimed_slabs=%llu bytes=%llu\n",
                    row.slabs, row.entries, row.releaseMs,
                    static_cast<unsigned long long>(row.reclaimedSlabs),
                    static_cast<unsigned long long>(row.reclaimedBytes));
    }

    std::ofstream json(outputDir / "persistence_benchmark_raw.json");
    json << "{\n";
    json << "  \"main\": {\n";
    json << "    \"chunks\": " << main.chunks << ",\n";
    json << "    \"build_ms\": " << main.buildMs << ",\n";
    json << "    \"save_ms\": " << main.saveMs << ",\n";
    json << "    \"pageout_ms\": " << main.pageOutMs << ",\n";
    json << "    \"pagein_ms\": " << main.pageInMs << ",\n";
    json << "    \"logical_resident_before\": " << main.residentBefore << ",\n";
    json << "    \"reserved_before_pageout\": " << main.reservedBeforePageOut
         << ",\n";
    json << "    \"reserved_after_pageout\": " << main.reservedAfterPageOut
         << ",\n";
    json << "    \"allocator_bytes_released\": " << main.allocatorReleased
         << ",\n";
    json << "    \"payload_bytes_released\": " << main.payloadReleased << ",\n";
    json << "    \"logical_bytes_removed\": " << main.logicalRemoved << ",\n";
    json << "    \"logical_resident_after\": " << main.logicalResidentAfter
         << ",\n";
    json << "    \"paged_out\": " << main.pagedOutCount << ",\n";
    json << "    \"page_in\": " << main.pageInCount << ",\n";
    json << "    \"page_out_refusals\": " << main.pageOutRefusals << ",\n";
    json << "    \"save_failed\": " << main.saveFailed << ",\n";
    json << "    \"peak_save_scratch_bytes\": " << main.transientPeakReserved
         << ",\n";
    json << "    \"rss_before_pageout\": " << main.rssBeforePageOut << ",\n";
    json << "    \"rss_after_pageout\": " << main.rssAfterPageOut << ",\n";
    json << "    \"rss_after_pagein\": " << main.rssAfterPageIn << ",\n";
    json << "    \"rss_reclaim_delta\": "
         << (main.rssBeforePageOut >= 0 && main.rssAfterPageOut >= 0
                 ? main.rssBeforePageOut - main.rssAfterPageOut
                 : -1)
         << "\n  },\n";
    json << "  \"aligned\": {\n";
    json << "    \"reserved_before\": " << aligned.reservedBefore << ",\n";
    json << "    \"reserved_after\": " << aligned.reservedAfter << ",\n";
    json << "    \"allocator_bytes_released\": " << aligned.allocatorReleased << ",\n";
    json << "    \"payload_bytes_released\": " << aligned.payloadReleased << ",\n";
    json << "    \"logical_before\": " << aligned.logicalBefore << ",\n";
    json << "    \"logical_bytes_removed\": " << aligned.logicalRemoved << ",\n";
    json << "    \"node_live_before\": " << aligned.nodeLiveBefore << ",\n";
    json << "    \"node_live_after\": " << aligned.nodeLiveAfter << ",\n";
    json << "    \"pageout_ms\": " << aligned.pageOutMs << ",\n";
    json << "    \"pagein_ms\": " << aligned.pageInMs << ",\n";
    json << "    \"rss_before\": " << aligned.rssBefore << ",\n";
    json << "    \"rss_after_pageout\": " << aligned.rssAfterPageOut << ",\n";
    json << "    \"rss_after_pagein\": " << aligned.rssAfterPageIn << "\n";
    json << "  },\n";
    json << "  \"scaling\": [\n";
    for (std::size_t i = 0; i < scaling.size(); ++i) {
        const ScalingRow& row = scaling[i];
        json << "    {\"workers\": " << row.workers
             << ", \"save_ms\": " << row.saveMs
             << ", \"load_ms\": " << row.loadMs
             << ", \"peak_save_scratch\": " << row.peakSaveScratch
             << ", \"peak_load_scratch\": " << row.peakLoadScratch << "}"
             << (i + 1 == scaling.size() ? "\n" : ",\n");
    }
    json << "  ],\n";
    json << "  \"failure_retry\": {\"failed_save_ms\": " << failure.failedSaveMs
         << ", \"retry_save_ms\": " << failure.retrySaveMs
         << ", \"failed_count\": " << failure.failedCount
         << ", \"final_resident\": " << failure.finalResident << "},\n";
    json << "  \"pagein_rollback\": {\"rollback_ms\": " << rollback.rollbackMs
         << ", \"retry_ms\": " << rollback.retryMs
         << ", \"allocator_bytes_released\": "
         << rollback.allocatorBytesReleased
         << ", \"final_resident\": " << rollback.finalResident << "},\n";
    json << "  \"payload_reclamation\": [\n";
    for (std::size_t i = 0; i < payload.size(); ++i) {
        const PayloadReclaimRow& row = payload[i];
        json << "    {\"slabs\": " << row.slabs
             << ", \"entries\": " << row.entries
             << ", \"release_ms\": " << row.releaseMs
             << ", \"reclaimed_slabs\": " << row.reclaimedSlabs
             << ", \"reclaimed_bytes\": " << row.reclaimedBytes << "}"
             << (i + 1 == payload.size() ? "\n" : ",\n");
    }
    json << "  ],\n";
    json << "  \"rss\": {\"start\": " << rssStart << ", \"end\": " << rssEnd
         << "}\n";
    json << "}\n";

    const bool ok =
        main.chunks > 0 && main.saveFailed == 0 &&
        main.pagedOutCount > 0 && main.pageInCount > 0 &&
        main.reservedAfterPageOut <= main.reservedBeforePageOut &&
        aligned.reservedAfter < aligned.reservedBefore &&
        aligned.allocatorReleased > 0u && aligned.nodeLiveAfter < aligned.nodeLiveBefore &&
        aligned.logicalRemoved > 0u &&
        failure.failedCount >= 1u && failure.finalResident == 1u &&
        rollback.finalResident == 1u &&
        scaling.size() == 3u &&
        !payload.empty() &&
        payload.back().reclaimedSlabs ==
            static_cast<std::uint64_t>(payload.back().slabs);
    return ok ? 0 : 1;
}
