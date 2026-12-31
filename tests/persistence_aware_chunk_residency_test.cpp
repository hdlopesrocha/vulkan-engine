// CPU-only acceptance tests for Phase 4 persistence-aware chunk residency:
// revision/mutation tracking, access protection, external-consumer gate,
// transactional page-out/page-in with exact restore, Task 27 accounting and
// pressure policy, payload reclamation hot path, lifecycle and concurrency.
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <algorithm>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/math/geometry/Vertex.hpp"
#include "src/core/memory/MemoryAccountingSnapshot.hpp"
#include "src/core/memory/MemoryBudgetConfig.hpp"
#include "src/core/memory/MemoryBudgetController.hpp"
#include "src/core/memory/MemoryRegionResidency.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/octree/Allocator.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeAllocator.hpp"
#include "src/geometry/octree/OctreeNode.hpp"
#include "src/geometry/octree/OctreeNodePayload.hpp"
#include "src/geometry/octree/OctreeNodePayloadPool.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/octree/residency/ChunkCodec.hpp"
#include "src/geometry/octree/residency/ChunkExternalConsumerGate.hpp"
#include "src/geometry/octree/residency/ChunkOctreeAttachment.hpp"
#include "src/geometry/octree/residency/ChunkPagerConfig.hpp"
#include "src/geometry/octree/residency/ChunkResidencyLease.hpp"
#include "src/geometry/octree/residency/ChunkResidencyManager.hpp"
#include "src/geometry/octree/residency/ChunkResidencyPin.hpp"
#include "src/geometry/octree/residency/ChunkSnapshotBuilder.hpp"
#include "src/geometry/sdf/core/SDF.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"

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

constexpr std::uint64_t kMiB = 1024ull * 1024ull;

MemoryBudgetConfig budgetConfig(std::uint64_t bytes) {
    MemoryBudgetConfig config;
    config.cpuBudgetBytes = bytes;
    config.gpuBudgetBytes = 0;
    config.totalEngineBudgetBytes = 0;
    config.safetyMarginFraction = 0.0;
    config.emergencyHeadroomFraction = 0.0;
    config.emergencyHeadroomBytes = 0;
    config.elevatedThreshold = 0.75;
    config.highThreshold = 0.88;
    config.criticalThreshold = 0.96;
    config.hysteresisFraction = 0.05;
    config.recoveryHoldSamples = 3;
    config.pressureUpdateIntervalMs = 0;
    config.elevatedBackgroundScale = 0.65;
    config.highDetailScale = 0.5;
    config.highBackgroundScale = 0.25;
    config.criticalDetailScale = 0.125;
    config.defaultRegionBudgetBytes = 0;
    config.subsystemBudgetBytes.fill(0);
    return config;
}


MemoryBudgetConfig pressureConfig(std::uint64_t bytes, double elevated,
                                  double high, double critical) {
    MemoryBudgetConfig config = budgetConfig(bytes);
    config.elevatedThreshold = elevated;
    config.highThreshold = high;
    config.criticalThreshold = critical;
    config.hysteresisFraction = 0.001;
    config.recoveryHoldSamples = 1;
    return config;
}

bool waitUntil(const std::function<bool()>& predicate, int timeoutMs = 5000) {
    const auto start = std::chrono::steady_clock::now();
    while (std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now() - start)
               .count() < timeoutMs) {
        if (predicate()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return predicate();
}

class TestGate : public ChunkExternalConsumerGate {
public:
    bool acknowledgeQuiescent(const ChunkKey&, std::uint64_t,
                              std::string* reason) override {
        if (!allowed) {
            if (reason != nullptr) *reason = "test consumer still active";
            return false;
        }
        return true;
    }
    bool allowed = true;
};


class ProbeGate : public ChunkExternalConsumerGate {
public:
    ProbeGate(ChunkResidencyManager& manager, const ChunkKey& key)
        : manager_(manager), key_(key) {}
    bool acknowledgeQuiescent(const ChunkKey&, std::uint64_t,
                              std::string* reason) override {
        ChunkResidencyPin pin(manager_, key_);
        ChunkResidencyLease lease(manager_, key_);
        ChunkResidencyLease reader(manager_, key_, true);
        pinAcquired = pin.valid();
        leaseAcquired = lease.valid();
        readerAcquired = reader.valid();
        if (!allowed) {
            if (reason != nullptr) *reason = "probe gate denies";
            return false;
        }
        return true;
    }
    ChunkResidencyManager& manager_;
    ChunkKey key_;
    bool allowed = true;
    bool pinAcquired = false;
    bool leaseAcquired = false;
    bool readerAcquired = false;
};


void applyBox(Octree& tree, const glm::vec3& center, float half,
              float minSize, int brush);

class EditingGate : public ChunkExternalConsumerGate {
public:
    EditingGate(Octree& tree, const ChunkKey& key)
        : tree_(tree), key_(key) {}
    bool acknowledgeQuiescent(const ChunkKey&, std::uint64_t,
                              std::string* reason) override {
        if (doEdit) {
            applyBox(tree_, glm::vec3(4.0f, 4.0f, 4.0f), 1.2f, 0.5f, 8);
            doEdit = false;
        }
        if (reason != nullptr) *reason = "edit raced page-out";
        return true;
    }
    Octree& tree_;
    ChunkKey key_;
    bool doEdit = true;
};

class RecordingListener : public ChunkLifecycleListener {
public:
    void onChunkLifecycleEvent(const ChunkLifecycleEvent& event) override {
        std::lock_guard<std::mutex> lock(mutex_);
        events_.push_back(event);
    }
    std::size_t count(ChunkLifecycleEvent::Kind kind) {
        std::lock_guard<std::mutex> lock(mutex_);
        std::size_t n = 0;
        for (const auto& event : events_)
            if (event.kind == kind) ++n;
        return n;
    }
private:
    std::mutex mutex_;
    std::vector<ChunkLifecycleEvent> events_;
};

ChunkKey makeKey(std::uint64_t worldHash, std::uint32_t layer,
                 std::int32_t x, std::int32_t y, std::int32_t z,
                 std::uint32_t level = 0) {
    ChunkKey key;
    key.worldIdHash = worldHash;
    key.layerId = layer;
    key.gridX = x;
    key.gridY = y;
    key.gridZ = z;
    key.chunkLevel = level;
    return key;
}

void applyBox(Octree& tree, const glm::vec3& center, float half,
              float minSize = 0.5f, int brush = 1) {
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

struct Fixture {
    std::string root;
    std::filesystem::path storePath;
    ChunkStoreManifest manifest;
    ChunkStoreFaults faults;
    std::shared_ptr<ChunkStore> store;
    MemoryBudgetController controller;
    std::shared_ptr<Octree> tree;
    ChunkResidencyConfig config;
    std::unique_ptr<ChunkResidencyManager> manager;
    TestGate gate;
    RecordingListener listener;
    ChunkKey key0;
    ChunkKey key1;
    std::uint64_t worldHash = 0;

    explicit Fixture(const std::string& name, bool withFaults = false,
                     std::uint64_t budget = 64ull * kMiB,
                     bool fixedCell = true, float chunkSize = 8.0f,
                     float rootLength = 32.0f, float pageOutDistance = 0.0f,
                     std::uint32_t maxSaves = 0,
                     std::uint32_t maxPageOuts = 0)
        : root(std::string(std::getenv("PERSISTENCE_RESIDENCY_TEST_DIR") != nullptr
                               ? std::getenv("PERSISTENCE_RESIDENCY_TEST_DIR")
                               : "logs/persistence-aware-chunk-residency") +
               "/" + name),
          storePath(root + "/store"),
          controller(budgetConfig(budget)) {
        std::filesystem::remove_all(root);
        std::filesystem::create_directories(root);
        ChunkStoreManifest::Spec spec;
        spec.worldId = "persistence-residency-test-world";
        spec.worldIdHash = ChunkStoreManifest::hashWorldId(spec.worldId);
        spec.latticeOrigin = glm::vec3(0.0f);
        spec.chunkSize = chunkSize;
        spec.hierarchyPolicy =
            fixedCell ? ChunkStoreManifest::HierarchyPolicy::FixedChunkCell
                      : ChunkStoreManifest::HierarchyPolicy::DyadicSubdivision;
        spec.rootMin = glm::vec3(0.0f);
        spec.rootLength = rootLength;
        spec.layers = {{1u, "Terrain", 0u}, {2u, "Water", 1u}, {9u, "Video", 2u}};
        manifest = ChunkStoreManifest::create(spec);
        worldHash = spec.worldIdHash;
        std::unique_ptr<ChunkStore> unique;
        ChunkResult created = ChunkStore::create(
            storePath.string(), manifest, unique,
            withFaults ? &faults : nullptr);
        check(created.success, "fixture store created");
        store = std::shared_ptr<ChunkStore>(std::move(unique));
        tree = std::make_shared<Octree>(
            BoundingCube(glm::vec3(0.0f), rootLength), chunkSize, &controller);
        config.enabled = true;
        config.store = store;
        config.pageOutDistance = pageOutDistance;
        if (maxSaves > 0u) config.maxChunksSavedPerMaintenance = maxSaves;
        if (maxPageOuts > 0u) config.maxChunksPagedOutPerMaintenance = maxPageOuts;
        config.pager.codec.maxSnapshotBytes = 1ull << 20;
        config.pager.codec.maxUncompressedBytes = 1ull << 20;
        config.pager.codec.maxStoredBytes = 2ull << 20;
        config.pager.maxSaveScratchBytes = 8ull << 20;
        config.pager.maxLoadScratchBytes = 8ull << 20;
        manager = std::make_unique<ChunkResidencyManager>(store, &controller,
                                                          config);
        ChunkResult initialized = manager->init();
        check(initialized.success, "fixture manager init");
        manager->setExternalConsumerGate(&gate);
        manager->addListener(&listener);
        key0 = makeKey(worldHash, 1u, 0, 0, 0);
        key1 = makeKey(worldHash, 1u, 1, 0, 0);
    }

    ~Fixture() {
        if (manager) manager->shutdown();
        manager.reset();
        tree.reset();
        store.reset();
    }

    bool waitFor(const std::function<bool()>& predicate, int timeoutMs = 5000) {
        const auto start = std::chrono::steady_clock::now();
        while (std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now() - start)
                   .count() < timeoutMs) {
            (void)manager->processCompletions();
            if (predicate()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        return predicate();
    }

    bool capture(const ChunkKey& key, ChunkSnapshot& out) {
        glm::vec3 min{0.0f};
        float length = 0.0f;
        if (!store->boundsForKey(key, min, length).success) return false;
        ChunkResult result = ChunkSnapshotBuilder::captureOctree(
            *tree, key, min, length, 1, config.pager.codec, out);
        return result.success;
    }
};

void buildTwoChunks(Fixture& f) {
    applyBox(*f.tree, glm::vec3(4.0f, 4.0f, 4.0f), 1.4f, 0.5f, 1);
    applyBox(*f.tree, glm::vec3(12.0f, 4.0f, 4.0f), 1.3f, 0.5f, 2);
}

void testSavePageOutPageInExact(const std::string& dir) {
    Fixture f(dir + "/basic");
    buildTwoChunks(f);
    check(f.manager->registerChunk(f.key0, f.tree).success,
          "register chunk 0");
    check(f.manager->registerChunk(f.key1, f.tree).success,
          "register chunk 1");

    ChunkSnapshot before;
    check(f.capture(f.key0, before) && before.nodes.size() > 4u,
          "chunk 0 has a nontrivial nested subtree");
    ChunkSnapshot before1;
    check(f.capture(f.key1, before1) && before1.nodes.size() > 0u,
          "chunk 1 has a resident subtree");

    ChunkResidencyRecord rec;
    check(f.manager->record(f.key0, rec) &&
              rec.residency == ChunkResidencyState::Resident &&
              rec.currentRevision == 1u && rec.dirty &&
              rec.logicalResidentBytes > 0u,
          "registered chunk is Resident and Dirty with logical bytes");
    MemoryRegionResidency::RegionRecord region;
    check(f.controller.regionResidency().find(
              ChunkResidencyManager::regionIdForKey(f.key0), region) &&
              region.authoritative &&
              region.category == MemoryCategory::AuthoritativeWorld &&
              region.state == MemoryRegionResidency::RegionState::Resident &&
              region.bytes == rec.logicalResidentBytes,
          "Task 27 authoritative region mirrors logical chunk bytes");
    check(!MemoryRegionResidency::isEvictable(region),
          "generic eviction rejects authoritative chunk");
    const std::uint64_t evictedBefore =
        f.controller.regionResidency().totalBytes();
    std::size_t evictedCount = 0;
    (void)f.controller.regionResidency().evictSafe(
        1ull << 30, MemorySubsystem::Octree, 32, &evictedCount);
    check(evictedCount == 0u &&
              f.controller.regionResidency().totalBytes() == evictedBefore &&
              f.manager->record(f.key0, rec) &&
              rec.residency == ChunkResidencyState::Resident,
          "generic evictSafe never pages out authoritative chunks");

    // Save revision 1 and wait for durable completion.
    check(f.manager->requestSave(f.key0).success, "request save chunk 0");
    check(f.waitFor([&] {
              ChunkResidencyRecord r;
              return f.manager->record(f.key0, r) &&
                     r.durability == ChunkDurabilityState::CleanPersisted &&
                     r.persistedRevision == 1u && !r.dirty;
          }),
          "save completes durable revision 1");
    check(f.store->hasChunkFile(f.key0), "persisted chunk file exists");
    check(f.manager->record(f.key0, rec) &&
              rec.fileBytes > 0u && rec.persistedLosslessExact &&
              rec.representation == ChunkRepresentationKind::ExactOctree,
          "persisted file metadata populated");
    check(f.controller.regionResidency().find(
              ChunkResidencyManager::regionIdForKey(f.key0), region) &&
              region.durableCurrent && region.persisted &&
              region.persistedRevision == 1u,
          "region reflects durable persisted current revision");

    // Saving/loading in-flight guards refuse page-out.
    check(f.manager->requestSave(f.key0).success,
          "queue second save of clean chunk");
    ChunkPageOutRefusalReason reason = ChunkPageOutRefusalReason::None;
    check(!f.manager->pageOut(f.key0, &reason).success &&
              reason == ChunkPageOutRefusalReason::SavingInFlight,
          "page-out refused while save is in flight");
    check(f.waitFor([&] {
              ChunkResidencyRecord r;
              return f.manager->record(f.key0, r) && !r.saveInFlight &&
                     r.durability == ChunkDurabilityState::CleanPersisted;
          }),
          "second clean save settles");

    // Gate missing / gate refusal must refuse page-out without detaching.
    f.manager->setExternalConsumerGate(nullptr);
    reason = ChunkPageOutRefusalReason::None;
    check(!f.manager->pageOut(f.key0, &reason).success &&
              reason == ChunkPageOutRefusalReason::ExternalConsumerGateMissing,
          "page-out refused without external-consumer gate");
    ChunkSnapshot stillThere;
    check(f.capture(f.key0, stillThere), "chunk remains attached after gate refusal");
    f.manager->setExternalConsumerGate(&f.gate);
    f.gate.allowed = false;
    reason = ChunkPageOutRefusalReason::None;
    check(!f.manager->pageOut(f.key0, &reason).success &&
              reason == ChunkPageOutRefusalReason::ExternalConsumerNotQuiescent,
          "page-out refused while external consumer gate denies quiescence");
    f.gate.allowed = true;

    // Access guards: pin, active lease, reader guard.
    {
        ChunkResidencyPin pin(*f.manager, f.key0);
        check(pin.valid(), "pin acquisition succeeds");
        reason = ChunkPageOutRefusalReason::None;
        check(!f.manager->pageOut(f.key0, &reason).success &&
                  reason == ChunkPageOutRefusalReason::Pinned,
              "page-out refused while pinned");
        ChunkResidencyPin moved(std::move(pin));
        check(moved.valid() && !pin.valid(), "pin move transfers ownership");
        ChunkResidencyPin nested(*f.manager, f.key0);
        check(nested.valid() && f.manager->record(f.key0, rec) &&
                  rec.pinCount == 2u,
              "nested pins count independently");
    }
    check(f.manager->record(f.key0, rec) && rec.pinCount == 0u,
          "pin release restores zero pin count");
    {
        ChunkResidencyLease lease(*f.manager, f.key0);
        check(lease.valid(), "active-user lease acquired");
        reason = ChunkPageOutRefusalReason::None;
        check(!f.manager->pageOut(f.key0, &reason).success &&
                  reason == ChunkPageOutRefusalReason::ActiveUsers,
              "page-out refused while active user lease held");
    }
    {
        ChunkResidencyLease reader(*f.manager, f.key0, true);
        check(reader.valid() && reader.readerGuard(),
              "reader snapshot guard acquired");
        reason = ChunkPageOutRefusalReason::None;
        check(!f.manager->pageOut(f.key0, &reason).success &&
                  reason == ChunkPageOutRefusalReason::ReaderGuard,
              "page-out refused while reader guard held");
    }
    check(f.manager->record(f.key0, rec) && rec.activeUsers == 0u &&
              rec.readerCount == 0u,
          "leases/reader guards release exactly once");

    // Successful page-out.
    const OctreeMemoryStats beforeDetach = f.tree->memoryStats();
    const std::uint64_t regionGenerationBefore = region.generation;
    check(f.manager->pageOut(f.key0, &reason).success &&
              reason == ChunkPageOutRefusalReason::None,
          "safe page-out detaches durable clean chunk");
    check(f.manager->record(f.key0, rec) &&
              rec.residency == ChunkResidencyState::PagedOut &&
              rec.logicalResidentBytes == 0u && rec.generation >= 2u,
          "record transitions to PagedOut after detach");
    ChunkSnapshot absent;
    check(!f.capture(f.key0, absent),
          "chunk subtree is absent from the live tree after detach");
    ChunkSnapshot chunk1After;
    check(f.capture(f.key1, chunk1After) && chunk1After == before1,
          "surviving sibling chunk remains intact with valid indices");
    const OctreeMemoryStats afterDetach = f.tree->memoryStats();
    check(afterDetach.nodeLive < beforeDetach.nodeLive &&
              afterDetach.payloadLiveReferences <
                  beforeDetach.payloadLiveReferences,
          "page-out released node and payload references");
    check(f.controller.regionResidency().find(
              ChunkResidencyManager::regionIdForKey(f.key0), region) &&
              region.state == MemoryRegionResidency::RegionState::Evicted &&
              region.bytes == 0u &&
              region.generation != regionGenerationBefore &&
              region.persistedRevision == 1u,
          "region transitions only after completed page-out");
    ChunkResidencyDiagnostics diag = f.manager->diagnostics();
    check(diag.pageOutSuccesses == 1u &&
              diag.totalLogicalBytesRemoved > 0u &&
              diag.totalAllocatorBytesReleased <=
                  diag.totalLogicalBytesRemoved + 4096u,
          "page-out diagnostics record logical and allocator release separately");
    check(f.manager->record(f.key1, rec) &&
              rec.residency == ChunkResidencyState::Resident,
          "sibling chunk untouched by page-out");

    // Transactional page-in restores exact authoritative data/version table.
    check(f.manager->requestPageIn(f.key0).success,
          "request page-in for paged-out chunk");
    reason = ChunkPageOutRefusalReason::None;
    check(!f.manager->pageOut(f.key0, &reason).success &&
              reason == ChunkPageOutRefusalReason::LoadingInFlight,
          "page-out refused while page-in is in flight");
    check(f.waitFor([&] {
              ChunkResidencyRecord r;
              return f.manager->record(f.key0, r) &&
                     r.residency == ChunkResidencyState::Resident &&
                     r.durability == ChunkDurabilityState::CleanPersisted;
          }),
          "page-in completes and becomes resident clean");
    ChunkSnapshot after;
    check(f.capture(f.key0, after) && after == before,
          "page-in restores exact SDF/material/UV/HSV/LOD/version subtree");
    check(f.capture(f.key1, chunk1After) && chunk1After == before1,
          "sibling chunk still preserved after page-in");
    check(f.manager->record(f.key0, rec) &&
              rec.logicalResidentBytes > 0u && rec.dirty == false &&
              rec.representation == ChunkRepresentationKind::ExactOctree,
          "page-in updates logical bytes and residency record");
    check(f.controller.regionResidency().find(
              ChunkResidencyManager::regionIdForKey(f.key0), region) &&
              region.state == MemoryRegionResidency::RegionState::Resident &&
              region.authoritative &&
              region.bytes == rec.logicalResidentBytes &&
              region.durableCurrent,
          "region becomes resident authoritative again after page-in");
    const MemoryAccountingSnapshot snapshot = f.controller.snapshot();
    check(snapshot.allocatedBytes == f.tree->memoryStats().reservedBytes &&
              snapshot.pendingAdmissionBytes == 0u &&
              snapshot.categories[static_cast<std::size_t>(
                                      MemoryCategory::AuthoritativeWorld)]
                      .usage.allocatedBytes == snapshot.allocatedBytes,
          "Task 27 authoritative and scratch accounting remain exact");
}


void testMutationRevisionsAndNoOp(const std::string& dir) {
    Fixture f(dir + "/mutation");
    buildTwoChunks(f);
    check(f.manager->registerChunk(f.key0, f.tree).success,
          "register mutation chunk 0");
    check(f.manager->registerChunk(f.key1, f.tree).success,
          "register mutation chunk 1");
    ChunkResidencyRecord r0;
    ChunkResidencyRecord r1;
    check(f.manager->record(f.key0, r0) && f.manager->record(f.key1, r1) &&
              r0.currentRevision == 1u && r1.currentRevision == 1u,
          "both chunks start at revision 1");

    // Exact no-op apply must not increment chunk revisions.
    applyBox(*f.tree, glm::vec3(4.0f, 4.0f, 4.0f), 1.4f, 0.5f, 1);
    check(f.manager->record(f.key0, r0) && f.manager->record(f.key1, r1) &&
              r0.currentRevision == 1u && r1.currentRevision == 1u &&
              r0.dirty && r1.dirty,
          "no-op apply does not bump chunk revisions");

    // Real material edit in chunk 0 bumps only chunk 0.
    applyBox(*f.tree, glm::vec3(4.0f, 4.0f, 4.0f), 1.4f, 0.5f, 7);
    check(f.manager->record(f.key0, r0) && f.manager->record(f.key1, r1) &&
              r0.currentRevision == 2u && r1.currentRevision == 1u,
          "mutation bumps affected chunk revision only");
    check(f.manager->record(f.key0, r0) &&
              r0.durability == ChunkDurabilityState::Dirty &&
              r0.lastSaveError.ok(),
          "mutation updates dirty durability ledger");

    // Save, then mutate during an active save: older completion stays stale.
    check(f.manager->requestSave(f.key0).success,
          "request save before concurrent edit");
    const bool active = waitUntil([&] {
        return f.manager->pager().diagnostics().activeSaveJobs > 0u ||
               f.manager->pager().diagnostics().savesCompleted > 0u;
    });
    check(active, "save job becomes active");
    applyBox(*f.tree, glm::vec3(4.0f, 4.0f, 4.0f), 1.4f, 0.5f, 9);
    check(f.waitFor([&] {
              ChunkResidencyRecord r;
              return f.manager->record(f.key0, r) && !r.saveInFlight &&
                     r.persistedRevision >= 1u;
          }),
          "active save settles");
    check(f.manager->record(f.key0, r0), "key0 record available");
    const bool newerDirty =
        r0.currentRevision > r0.persistedRevision && r0.dirty &&
        r0.durability == ChunkDurabilityState::Dirty;
    check(newerDirty, "edit during active save leaves newer revision dirty");
    ChunkPageOutRefusalReason reason = ChunkPageOutRefusalReason::None;
    check(!f.manager->pageOut(f.key0, &reason).success &&
              reason != ChunkPageOutRefusalReason::None &&
              reason != ChunkPageOutRefusalReason::ExternalConsumerNotQuiescent,
          "stale save completion never authorizes page-out");
    ChunkSnapshot current;
    check(f.capture(f.key0, current), "dirty chunk remains resident");

    // Clean save now succeeds and permits page-out.
    check(f.manager->requestSave(f.key0, ChunkPriority::High).success,
          "request clean save");
    check(f.waitFor([&] {
              ChunkResidencyRecord r;
              return f.manager->record(f.key0, r) &&
                     r.durability == ChunkDurabilityState::CleanPersisted &&
                     r.persistedRevision == r.currentRevision && !r.dirty;
          }),
          "newer revision persists cleanly");
    check(f.manager->pageOut(f.key0).success,
          "clean current revision pages out");
    check(f.manager->record(f.key0, r0) &&
              r0.residency == ChunkResidencyState::PagedOut &&
              r0.persistedRevision == r0.currentRevision,
          "page-out retains exact durable revision");
}

void testFailedSaveAndCancelledLoad(const std::string& dir) {
    Fixture f(dir + "/failure", true);
    buildTwoChunks(f);
    check(f.manager->registerChunk(f.key0, f.tree).success &&
              f.manager->registerChunk(f.key1, f.tree).success,
          "register chunks for failure test");
    f.faults.failWrite = true;
    check(f.manager->requestSave(f.key0).success,
          "request save with injected write failure");
    check(f.waitFor([&] {
              ChunkResidencyRecord r;
              return f.manager->record(f.key0, r) && !r.saveInFlight &&
                     !r.lastSaveError.ok();
          }),
          "failed save completes with error");
    ChunkResidencyRecord r0;
    check(f.manager->record(f.key0, r0) && r0.residency ==
              ChunkResidencyState::Resident &&
              r0.durability == ChunkDurabilityState::Dirty && r0.dirty &&
              !r0.hasPersistedFile,
          "failed save leaves chunk dirty and resident");
    ChunkPageOutRefusalReason reason = ChunkPageOutRefusalReason::None;
    check(!f.manager->pageOut(f.key0, &reason).success &&
              f.manager->record(f.key0, r0) &&
              r0.residency == ChunkResidencyState::Resident,
          "failed save never permits page-out");
    ChunkSnapshot still;
    check(f.capture(f.key0, still), "failed save preserves live subtree");
    f.faults.failWrite = false;
    check(f.manager->requestSave(f.key0).success,
          "retry save after clearing failure");
    check(f.waitFor([&] {
              ChunkResidencyRecord r;
              return f.manager->record(f.key0, r) &&
                     r.durability == ChunkDurabilityState::CleanPersisted &&
                     !r.dirty;
          }),
          "retried save succeeds");

    // Coalesced page-in cancellation: no attach after all waiters cancel.
    check(f.manager->pageOut(f.key0).success, "page-out clean key0");
    std::uint64_t t1 = 0;
    std::uint64_t t2 = 0;
    check(f.manager->requestPageIn(f.key0, ChunkPriority::Normal, &t1).success,
          "first page-in request enqueued");
    check(f.manager->requestPageIn(f.key0, ChunkPriority::Normal, &t2).success,
          "second page-in request coalesces");
    check(t1 != 0u && t2 != 0u && t1 != t2,
          "coalesced waiters receive distinct tickets");
    check(f.manager->record(f.key0, r0) &&
              r0.residency == ChunkResidencyState::Loading &&
              r0.pendingLoadWaiters == 2u,
          "loading chunk records two waiters");
    check(f.manager->cancelLoadRequest(t1).success &&
              f.manager->record(f.key0, r0) &&
              r0.residency == ChunkResidencyState::Loading &&
              r0.pendingLoadWaiters == 1u,
          "cancelling one waiter keeps page-in pending");
    check(f.manager->cancelLoadRequest(t2).success &&
              f.manager->record(f.key0, r0) &&
              r0.residency == ChunkResidencyState::PagedOut &&
              r0.pendingLoadWaiters == 0u,
          "cancelling last waiter aborts queued/active load");
    (void)f.waitFor([&] {
        ChunkResidencyRecord r;
        return f.manager->record(f.key0, r) &&
               r.residency == ChunkResidencyState::Resident;
    }, 100);
    check(f.manager->record(f.key0, r0) &&
              r0.residency == ChunkResidencyState::PagedOut,
          "cancelled page-in never attaches chunk");
    ChunkSnapshot absent;
    check(!f.capture(f.key0, absent),
          "cancelled page-in leaves subtree detached");
    check(f.store->hasChunkFile(f.key0),
          "cancelled page-in leaves persisted file intact");
    check(f.manager->requestPageIn(f.key0, ChunkPriority::High).success &&
              f.waitFor([&] {
                  ChunkResidencyRecord r;
                  return f.manager->record(f.key0, r) &&
                         r.residency == ChunkResidencyState::Resident;
              }),
          "later page-in succeeds after cancellation");
}

void testSharedSlabAndDenseReclamation(const std::string& dir) {
    // Two small chunks sharing slabs: detaching one must not claim slab bytes.
    {
        Fixture f(dir + "/shared");
        applyBox(*f.tree, glm::vec3(4.0f, 4.0f, 4.0f), 1.0f, 2.0f, 1);
        applyBox(*f.tree, glm::vec3(12.0f, 4.0f, 4.0f), 1.0f, 2.0f, 2);
        check(f.manager->registerChunk(f.key0, f.tree).success &&
                  f.manager->registerChunk(f.key1, f.tree).success,
              "register shared-slab chunks");
        check(f.manager->requestSave(f.key0).success &&
                  f.waitFor([&] {
                      ChunkResidencyRecord r;
                      return f.manager->record(f.key0, r) &&
                             r.durability ==
                                 ChunkDurabilityState::CleanPersisted;
                  }),
              "save shared-slab chunk 0");
        ChunkSnapshot before1;
        check(f.capture(f.key1, before1), "capture sibling before detach");
        const OctreeMemoryStats before = f.tree->memoryStats();
        check(f.manager->pageOut(f.key0).success,
              "page-out shared-slab chunk 0");
        const OctreeMemoryStats after = f.tree->memoryStats();
        ChunkSnapshot after1;
        check(f.capture(f.key1, after1) && after1 == before1,
              "sibling remains exact while sharing slabs");
        ChunkResidencyRecord r0;
        check(f.manager->record(f.key0, r0) &&
                  r0.logicalResidentBytes == 0u &&
                  r0.lastLogicalBytesRemoved > 0u &&
                  r0.lastAllocatorBytesReleased == 0u &&
                  after.reservedBytes == before.reservedBytes &&
                  after.nodeLive < before.nodeLive,
              "shared slabs report logical removal but zero allocator release");
        check(f.manager->record(f.key1, r0) &&
                  r0.residency == ChunkResidencyState::Resident,
              "sibling chunk stays resident");
    }
    // Large dense chunk isolates slabs so detach actually reclaims capacity.
    {
        Fixture f(dir + "/dense");
        applyBox(*f.tree, glm::vec3(4.0f, 4.0f, 4.0f), 3.0f, 0.25f, 1);
        check(f.manager->registerChunk(f.key0, f.tree).success,
              "register dense chunk");
        ChunkSnapshot before;
        check(f.capture(f.key0, before) && before.nodes.size() > 1024u,
              "dense chunk spans multiple node slabs");
        check(f.manager->requestSave(f.key0).success &&
                  f.waitFor([&] {
                      ChunkResidencyRecord r;
                      return f.manager->record(f.key0, r) &&
                             r.durability ==
                                 ChunkDurabilityState::CleanPersisted;
                  }),
              "save dense chunk");
        const OctreeMemoryStats beforeStats = f.tree->memoryStats();
        check(f.manager->pageOut(f.key0).success, "page-out dense chunk");
        const OctreeMemoryStats afterStats = f.tree->memoryStats();
        ChunkResidencyRecord r;
        check(f.manager->record(f.key0, r) &&
                  r.lastAllocatorBytesReleased > 0u &&
                  r.lastAllocatorBytesReleased <=
                      r.lastLogicalBytesRemoved + 4096u &&
                  afterStats.reservedBytes < beforeStats.reservedBytes &&
                  afterStats.nodeLive < beforeStats.nodeLive,
              "dense page-out reclaims real allocator slab capacity");
        const MemoryAccountingSnapshot snapshot = f.controller.snapshot();
        check(snapshot.allocatedBytes == afterStats.reservedBytes,
              "allocator and Task 27 accounting agree after dense page-out");
    }
}

void testPageInDenialRollback(const std::string& dir) {
    Fixture f(dir + "/denial");
    applyBox(*f.tree, glm::vec3(4.0f, 4.0f, 4.0f), 3.0f, 0.25f, 1);
    check(f.manager->registerChunk(f.key0, f.tree).success,
          "register dense chunk for denial");
    check(f.manager->requestSave(f.key0).success &&
              f.waitFor([&] {
                  ChunkResidencyRecord r;
                  return f.manager->record(f.key0, r) &&
                         r.durability ==
                             ChunkDurabilityState::CleanPersisted;
              }),
          "save before denial test");
    ChunkSnapshot before;
    check(f.capture(f.key0, before), "capture before page-out");
    check(f.manager->pageOut(f.key0).success,
          "page-out before denial test");
    const std::uint64_t baseAllocated =
        f.controller.snapshot().allocatedBytes;
    const std::uint64_t octreeAllocated =
        f.controller.snapshot()
            .subsystems[static_cast<std::size_t>(MemorySubsystem::Octree)]
            .usage.allocatedBytes;
    f.controller.setSubsystemBudget(MemorySubsystem::Octree, octreeAllocated);
    check(f.manager->requestPageIn(f.key0, ChunkPriority::High).success,
          "request page-in with tight Octree subsystem budget");
    check(f.waitFor([&] {
              ChunkResidencyRecord r;
              return f.manager->record(f.key0, r) &&
                     r.residency == ChunkResidencyState::PagedOut &&
                     !r.loadInFlight && !r.lastLoadError.ok();
          }),
          "node allocation denial rolls back and stays PagedOut");
    ChunkResidencyRecord r;
    check(f.manager->record(f.key0, r) &&
              r.residency == ChunkResidencyState::PagedOut &&
              !r.pendingAttach && r.logicalResidentBytes == 0u,
          "denied page-in leaves chunk retryable PagedOut");
    ChunkSnapshot absent;
    check(!f.capture(f.key0, absent),
          "denied page-in publishes no partial subtree");
    check(f.store->hasChunkFile(f.key0),
          "denied page-in leaves persisted file untouched");
    const MemoryAccountingSnapshot afterDeny = f.controller.snapshot();
    check(afterDeny.allocatedBytes == baseAllocated &&
              afterDeny.pendingAdmissionBytes == 0u &&
              afterDeny.categories[static_cast<std::size_t>(
                                      MemoryCategory::Transient)]
                      .usage.allocatedBytes == 0u,
          "denied page-in releases scratch and staged allocations exactly");
    f.controller.setSubsystemBudget(MemorySubsystem::Octree, 0);
    check(f.manager->requestPageIn(f.key0, ChunkPriority::High).success &&
              f.waitFor([&] {
                  ChunkResidencyRecord record;
                  return f.manager->record(f.key0, record) &&
                         record.residency == ChunkResidencyState::Resident;
              }),
          "retry page-in succeeds after budget recovery");
    ChunkSnapshot after;
    check(f.capture(f.key0, after) && after == before,
          "retried page-in restores exact chunk");
}

void testRootRefusalAndMismatchCorruption(const std::string& dir) {
    // Root chunk cannot be detached even when saved/clean/gated.
    {
        Fixture f(dir + "/root", false, 64ull * kMiB, true, 32.0f, 32.0f);
        applyBox(*f.tree, glm::vec3(16.0f, 16.0f, 16.0f), 2.0f, 2.0f, 1);
        check(f.manager->registerChunk(f.key0, f.tree).success,
              "register root chunk");
        check(f.manager->requestSave(f.key0).success &&
                  f.waitFor([&] {
                      ChunkResidencyRecord r;
                      return f.manager->record(f.key0, r) &&
                             r.durability ==
                                 ChunkDurabilityState::CleanPersisted;
                  }),
              "save root chunk");
        ChunkPageOutRefusalReason reason = ChunkPageOutRefusalReason::None;
        check(!f.manager->pageOut(f.key0, &reason).success &&
                  reason == ChunkPageOutRefusalReason::RootOrSkeleton,
              "root/skeleton chunk page-out refused");
        ChunkSnapshot still;
        check(f.capture(f.key0, still), "root chunk remains attached");
    }
    // Corrupt persisted file fails page-in safely without deleting the file.
    {
        Fixture f(dir + "/corrupt");
        buildTwoChunks(f);
        check(f.manager->registerChunk(f.key0, f.tree).success &&
                  f.manager->registerChunk(f.key1, f.tree).success,
              "register corrupt-test chunks");
        check(f.manager->requestSave(f.key0).success &&
                  f.waitFor([&] {
                      ChunkResidencyRecord r;
                      return f.manager->record(f.key0, r) &&
                             r.durability ==
                                 ChunkDurabilityState::CleanPersisted;
                  }),
              "save before corruption");
        check(f.manager->pageOut(f.key0).success, "page-out before corruption");
        const std::string chunkPath = f.store->chunkPath(f.key0);
        {
            std::ofstream out(chunkPath, std::ios::binary | std::ios::trunc);
            const char garbage[32] = {'B', 'A', 'D', '!'};
            out.write(garbage, sizeof(garbage));
        }
        check(f.store->hasChunkFile(f.key0), "corrupt file remains on disk");
        check(f.manager->requestPageIn(f.key0, ChunkPriority::High).success,
              "request page-in of corrupt file");
        check(f.waitFor([&] {
                  ChunkResidencyRecord r;
                  return f.manager->record(f.key0, r) &&
                         r.residency == ChunkResidencyState::Failed &&
                         !r.loadInFlight;
              }),
              "corrupt file fails page-in cleanly");
        ChunkResidencyRecord r;
        check(f.manager->record(f.key0, r) &&
                  r.residency == ChunkResidencyState::Failed &&
                  !r.lastLoadError.ok() && r.logicalResidentBytes == 0u,
              "corrupt page-in records failure and remains detached");
        ChunkSnapshot absent;
        check(!f.capture(f.key0, absent),
              "corrupt page-in publishes no partial subtree");
        check(f.store->hasChunkFile(f.key0),
              "corrupt file is not removed by failed page-in");
        check(f.manager->diagnostics().corruptFileCount >= 1u,
              "corrupt file diagnostic counted");
    }
    // Persisted revision mismatch (valid file with a different revision).
    {
        Fixture f(dir + "/mismatch");
        buildTwoChunks(f);
        check(f.manager->registerChunk(f.key0, f.tree).success &&
                  f.manager->registerChunk(f.key1, f.tree).success,
              "register mismatch-test chunks");
        check(f.manager->requestSave(f.key0).success &&
                  f.waitFor([&] {
                      ChunkResidencyRecord r;
                      return f.manager->record(f.key0, r) &&
                             r.durability ==
                                 ChunkDurabilityState::CleanPersisted;
                  }),
              "save before revision mismatch");
        check(f.manager->pageOut(f.key0).success,
              "page-out before revision mismatch");
        ChunkFileHeader header;
        std::vector<std::uint8_t> payload;
        check(f.store->readChunk(f.key0, f.config.pager.codec, header, payload)
                  .success,
              "read stored chunk before revision mutation");
        ChunkFileHeader::Spec spec = header.spec();
        spec.chunkRevision += 9u;
        const ChunkFileHeader modified = ChunkFileHeader::fromSpec(spec);
        check(f.store->publishChunk(f.key0, modified, payload).success,
              "republish file with mismatched revision");
        check(f.manager->requestPageIn(f.key0, ChunkPriority::High).success,
              "request page-in of mismatched revision");
        check(f.waitFor([&] {
                  ChunkResidencyRecord r;
                  return f.manager->record(f.key0, r) &&
                         r.residency == ChunkResidencyState::Failed &&
                         !r.loadInFlight;
              }),
              "revision mismatch rejects page-in");
        ChunkResidencyRecord r;
        check(f.manager->record(f.key0, r) &&
                  r.residency == ChunkResidencyState::Failed &&
                  r.lastLoadError.code == ChunkErrorCode::InvalidSnapshot,
              "revision mismatch reports typed failure");
        check(f.manager->diagnostics().revisionMismatches >= 1u,
              "revision mismatch diagnostic counted");
        ChunkSnapshot absent;
        check(!f.capture(f.key0, absent),
              "revision mismatch publishes no subtree");
    }
}

void testReopenStorePageIn(const std::string& dir) {
    Fixture first(dir + "/reopen-first");
    buildTwoChunks(first);
    check(first.manager->registerChunk(first.key0, first.tree).success &&
              first.manager->registerChunk(first.key1, first.tree).success,
          "register reopen chunks");
    check(first.manager->requestSave(first.key0).success &&
              first.waitFor([&] {
                  ChunkResidencyRecord r;
                  return first.manager->record(first.key0, r) &&
                         r.durability ==
                             ChunkDurabilityState::CleanPersisted;
              }),
          "save chunk before reopen");
    ChunkSnapshot saved;
    check(first.capture(first.key0, saved), "capture saved chunk");
    check(first.manager->pageOut(first.key0).success,
          "page-out chunk before reopen");
    first.manager->shutdown();
    first.manager.reset();
    first.tree.reset();
    first.store.reset();

    // Reopen the same store after restart (same root directory).
    std::unique_ptr<ChunkStore> unique;
    check(ChunkStore::open(first.root + "/store", unique).success,
          "reopen store after restart");
    std::shared_ptr<ChunkStore> store(std::move(unique));
    MemoryBudgetController controller(budgetConfig(64ull * kMiB));
    auto tree = std::make_shared<Octree>(BoundingCube(glm::vec3(0.0f), 32.0f),
                                        8.0f, &controller);
    // Recreate only the parent-anchor skeleton (root -> 16 m node) needed to
    // attach the paged-out 8 m chunk cell; leave the target cell absent.
    OctreeNode* parent16 = tree->allocator->allocate();
    check(parent16 != nullptr, "allocate reopen parent anchor");
    parent16->init(glm::vec3(8.0f));
    parent16->setType(SpaceType::Surface);
    OctreeNode* rootChildren[8] = {parent16, nullptr, nullptr, nullptr,
                                   nullptr, nullptr, nullptr, nullptr};
    check(tree->root->setChildren(*tree->allocator, rootChildren),
          "attach reopen parent anchor skeleton");
    ChunkResidencyConfig config;
    config.enabled = true;
    config.store = store;
    config.pager.codec.maxSnapshotBytes = 1ull << 20;
    config.pager.codec.maxUncompressedBytes = 1ull << 20;
    config.pager.codec.maxStoredBytes = 2ull << 20;
    config.pager.maxSaveScratchBytes = 8ull << 20;
    config.pager.maxLoadScratchBytes = 8ull << 20;
    ChunkResidencyManager manager(store, &controller, config);
    check(manager.init().success, "reopened manager init");
    TestGate gate;
    manager.setExternalConsumerGate(&gate);
    check(manager.registerChunk(first.key0, tree).success,
          "register persisted-absent chunk after reopen");
    ChunkResidencyRecord r;
    check(manager.record(first.key0, r) &&
              r.residency == ChunkResidencyState::PagedOut &&
              r.hasPersistedFile && r.persistedRevision == 1u &&
              r.representation == ChunkRepresentationKind::ExactOctree,
          "reopen seeds persisted metadata from store header");
    check(manager.requestPageIn(first.key0, ChunkPriority::High).success &&
              waitUntil([&] {
                  (void)manager.processCompletions();
                  ChunkResidencyRecord record;
                  return manager.record(first.key0, record) &&
                         record.residency == ChunkResidencyState::Resident;
              }),
          "paged-out chunk restores from reopened store");
    ChunkSnapshot restored;
    ChunkResult capture = ChunkSnapshotBuilder::captureOctree(
        *tree, first.key0, saved.cubeMin, saved.cubeLength, 1,
        config.pager.codec, restored);
    check(capture.success && restored == saved,
          "reopened store page-in restores exact snapshot");
    manager.shutdown();
}


void testTask27PressurePolicyAndScratch(const std::string& dir) {
    Fixture f(dir + "/pressure", false, 64ull * kMiB, true, 8.0f, 32.0f,
              0.0f, 1u, 2u);
    const ChunkKey key2 = makeKey(f.worldHash, 1u, 2, 0, 0);
    applyBox(*f.tree, glm::vec3(4.0f, 4.0f, 4.0f), 2.5f, 0.25f, 1);
    applyBox(*f.tree, glm::vec3(12.0f, 4.0f, 4.0f), 2.5f, 0.25f, 2);
    applyBox(*f.tree, glm::vec3(20.0f, 4.0f, 4.0f), 2.5f, 0.25f, 3);
    check(f.manager->registerChunk(f.key0, f.tree).success &&
              f.manager->registerChunk(f.key1, f.tree).success &&
              f.manager->registerChunk(key2, f.tree).success,
          "register pressure-policy chunks");
    f.manager->touch(f.key0, 100.0f);
    f.manager->touch(f.key1, 10.0f);
    f.manager->touch(key2, 1.0f);

    // Save key2 clean; leave key0/key1 dirty.
    check(f.manager->requestSave(key2).success &&
              f.waitFor([&] {
                  ChunkResidencyRecord r;
                  return f.manager->record(key2, r) &&
                         r.durability ==
                             ChunkDurabilityState::CleanPersisted;
              }),
          "save key2 for pressure page-out candidate");
    // Configure low thresholds so the simulated pressure ratio lands in High
    // with generous absolute headroom for transient pager scratch.
    f.controller.configure(pressureConfig(64ull * kMiB, 0.01, 0.06, 0.10));
    const std::uint64_t allocated = f.controller.snapshot().allocatedBytes;
    f.controller.setCpuBudgetBytes(
        allocated > 0 ? allocated * 100ull / 8ull : 1ull);
    ChunkResult maintained = f.manager->maintenance();
    check(maintained.success, "pressure maintenance runs");
    const MemoryPressureLevel level = f.controller.pressureLevel();
    check(level == MemoryPressureLevel::High ||
              level == MemoryPressureLevel::Critical,
          "simulated budget produces High/Critical pressure");
    ChunkResidencyDiagnostics diag = f.manager->diagnostics();
    check(diag.maintenanceRuns >= 1u && diag.maintenanceSavesRequested >= 1u,
          "pressure maintenance requests bounded dirty saves");
    ChunkResidencyRecord r0;
    ChunkResidencyRecord r1;
    check(f.manager->record(f.key0, r0) && f.manager->record(f.key1, r1) &&
              r0.saveRequested && !r1.saveRequested,
          "pressure saving prioritizes distant dirty chunk first");
    // key2 is clean persisted and eligible under pressure; gate allows detach.
    check(f.waitFor([&] {
              ChunkResidencyRecord r;
              return f.manager->record(key2, r) &&
                     r.residency == ChunkResidencyState::PagedOut;
          }),
          "pressure maintenance pages out clean persisted chunk");
    diag = f.manager->diagnostics();
    check(diag.pageOutSuccesses >= 1u && diag.maintenancePageOuts >= 1u,
          "pressure page-out diagnostics updated");
    // Let requested saves settle (scratch admission must complete under High).
    check(f.waitFor([&] {
              ChunkResidencyRecord r;
              return f.manager->record(f.key0, r) &&
                     r.durability == ChunkDurabilityState::CleanPersisted;
          }, 10000),
          "pressure-requested save completes with bounded scratch admission");
    const MemoryAccountingSnapshot afterSave = f.controller.snapshot();
    check(afterSave.pendingAdmissionBytes == 0u &&
              afterSave.categories[static_cast<std::size_t>(
                                      MemoryCategory::Transient)]
                      .usage.allocatedBytes == 0u,
          "transient save scratch releases exactly once");

    // Defer low-priority page-in under pressure, then resume in maintenance.
    f.manager->touch(key2, 80.0f);
    ChunkResult suppressed =
        f.manager->requestPageIn(key2, ChunkPriority::Prefetch);
    check(!suppressed.success &&
              suppressed.error.code ==
                  ChunkErrorCode::MemoryBudgetUnavailable,
          "speculative page-in suppressed under pressure");
    ChunkResidencyRecord r2;
    check(f.manager->record(key2, r2) && r2.deferredLoad &&
              r2.residency == ChunkResidencyState::PagedOut,
          "suppressed page-in stays paged out and deferred");
    diag = f.manager->diagnostics();
    check(diag.pageInSuppressed >= 1u, "page-in suppression diagnostic counted");

    f.controller.setCpuBudgetBytes(64ull * kMiB);
    check(f.manager->maintenance().success,
          "maintenance resumes deferred page-in at Normal pressure");
    check(f.waitFor([&] {
              (void)f.manager->maintenance();
              ChunkResidencyRecord r;
              return f.manager->record(key2, r) &&
                     r.residency == ChunkResidencyState::Resident &&
                     !r.deferredLoad;
          }),
          "deferred page-in completes after pressure recovery");
    diag = f.manager->diagnostics();
    check(diag.maintenanceDeferredLoads >= 1u &&
              diag.pressureLevel ==
                  static_cast<std::uint64_t>(MemoryPressureLevel::Normal),
          "deferred page-in diagnostic and pressure level reported");
    const MemoryAccountingSnapshot finalSnapshot = f.controller.snapshot();
    check(finalSnapshot.pendingAdmissionBytes == 0u &&
              finalSnapshot.categories[static_cast<std::size_t>(
                                           MemoryCategory::Transient)]
                      .usage.allocatedBytes == 0u &&
              finalSnapshot.allocatedBytes ==
                  f.tree->memoryStats().reservedBytes,
          "Task 27 accounting balances after pressure saves/loads");
}

void testNormalDistancePolicy(const std::string& dir) {
    Fixture f(dir + "/distance", false, 64ull * kMiB, true, 8.0f, 32.0f,
              10.0f);
    applyBox(*f.tree, glm::vec3(4.0f, 4.0f, 4.0f), 1.4f, 0.5f, 1);
    check(f.manager->registerChunk(f.key0, f.tree).success &&
              f.manager->requestSave(f.key0).success &&
              f.waitFor([&] {
                  ChunkResidencyRecord r;
                  return f.manager->record(f.key0, r) &&
                         r.durability ==
                             ChunkDurabilityState::CleanPersisted;
              }),
          "save chunk for distance policy");
    f.manager->touch(f.key0, 2.0f);
    check(f.manager->maintenance().success,
          "normal maintenance with near chunk keeps it resident");
    ChunkResidencyRecord r;
    check(f.manager->record(f.key0, r) &&
              r.residency == ChunkResidencyState::Resident &&
              f.manager->diagnostics().maintenancePageOuts == 0u,
          "near clean chunk not paged out under threshold");
    f.manager->touch(f.key0, 25.0f);
    check(f.manager->maintenance().success,
          "normal maintenance pages out distant clean chunk");
    check(f.manager->record(f.key0, r) &&
              r.residency == ChunkResidencyState::PagedOut &&
              f.manager->diagnostics().maintenancePageOuts >= 1u,
          "distance policy pages out beyond configured threshold");
}

void testRegionalStatePreservation(const std::string& dir) {
    Fixture f(dir + "/region");
    buildTwoChunks(f);
    check(f.manager->registerChunk(f.key0, f.tree).success,
          "register region chunk");
    const MemoryRegionId rid =
        ChunkResidencyManager::regionIdForKey(f.key0);
    MemoryRegionResidency::RegionRecord region;
    check(f.controller.regionResidency().find(rid, region) &&
              region.pinCount == 0u && region.activeUsers == 0u,
          "region starts unpinned");
    {
        ChunkResidencyPin pin(*f.manager, f.key0);
        ChunkResidencyLease lease(*f.manager, f.key0);
        ChunkResidencyLease reader(*f.manager, f.key0, true);
        check(pin.valid() && lease.valid() && reader.valid(),
              "combined protection guards acquired");
        check(f.controller.regionResidency().find(rid, region) &&
                  region.pinCount == 1u && region.activeUsers == 2u,
              "region mirrors pin/active/reader protection counts");
        // Metadata refresh must preserve runtime protection fields.
        f.manager->touch(f.key0, 12.0f);
        check(f.manager->markDirty(f.key0).success,
              "mark dirty refreshes region metadata");
        check(f.controller.regionResidency().find(rid, region) &&
                  region.pinCount == 1u && region.activeUsers == 2u &&
                  region.inFlight == false,
              "metadata update preserves pin/active runtime fields");
    }
    check(f.controller.regionResidency().find(rid, region) &&
              region.pinCount == 0u && region.activeUsers == 0u,
          "region protection counts return to zero");
}

void testConcurrentEditingAndRepeatedPaging(const std::string& dir) {
    Fixture f(dir + "/concurrent");
    buildTwoChunks(f);
    check(f.manager->registerChunk(f.key0, f.tree).success &&
              f.manager->registerChunk(f.key1, f.tree).success,
          "register concurrency chunks");
    std::atomic<bool> stop{false};
    std::atomic<int> edits{0};
    std::thread editor([&] {
        for (int i = 0; i < 20; ++i) {
            applyBox(*f.tree, glm::vec3(4.0f, 4.0f, 4.0f), 1.1f, 0.25f,
                     (i % 5) + 1);
            edits.fetch_add(1, std::memory_order_relaxed);
            applyBox(*f.tree, glm::vec3(12.0f, 4.0f, 4.0f), 1.1f, 0.25f,
                     (i % 3) + 3);
            (void)f.manager->maintenance();
        }
        stop.store(true, std::memory_order_relaxed);
    });
    while (!stop.load(std::memory_order_relaxed)) {
        (void)f.manager->maintenance();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    editor.join();
    check(edits.load() == 20, "concurrent editor completed edits");
    ChunkResidencyRecord r0;
    ChunkResidencyRecord r1;
    check(f.manager->record(f.key0, r0) && f.manager->record(f.key1, r1) &&
              r0.currentRevision >= 2u && r1.currentRevision >= 2u,
          "concurrent edits monotonically advance chunk revisions");

    // Save both current revisions and repeat page-out/page-in cycles.
    check(f.manager->requestSave(f.key0, ChunkPriority::High).success &&
              f.manager->requestSave(f.key1, ChunkPriority::High).success,
          "request saves after concurrent editing");
    check(f.waitFor([&] {
              ChunkResidencyRecord a;
              ChunkResidencyRecord b;
              return f.manager->record(f.key0, a) &&
                     f.manager->record(f.key1, b) &&
                     a.durability == ChunkDurabilityState::CleanPersisted &&
                     b.durability == ChunkDurabilityState::CleanPersisted &&
                     !a.dirty && !b.dirty;
          }, 10000),
          "both chunks persist current revisions");
    ChunkSnapshot saved0;
    ChunkSnapshot saved1;
    check(f.capture(f.key0, saved0) && f.capture(f.key1, saved1),
          "capture chunks before repeated paging");
    for (int cycle = 0; cycle < 3; ++cycle) {
        check(f.manager->pageOut(f.key0).success,
              "repeated page-out succeeds");
        ChunkSnapshot sibling;
        check(f.capture(f.key1, sibling) && sibling == saved1,
              "surviving sibling exact across repeated page-out");
        check(f.manager->requestPageIn(f.key0, ChunkPriority::High).success &&
                  f.waitFor([&] {
                      ChunkResidencyRecord r;
                      return f.manager->record(f.key0, r) &&
                             r.residency ==
                                 ChunkResidencyState::Resident;
                  }),
              "repeated page-in succeeds");
        ChunkSnapshot restored;
        check(f.capture(f.key0, restored) && restored == saved0,
              "repeated page-in preserves exact chunk data");
    }
    const MemoryAccountingSnapshot snapshot = f.controller.snapshot();
    check(snapshot.allocatedBytes == f.tree->memoryStats().reservedBytes &&
              snapshot.pendingAdmissionBytes == 0u,
          "repeated paging leaves Task 27 accounting balanced");
}

void testResetRaceAndUnregisterLifecycle(const std::string& dir) {
    // Page-in racing a tree reset must not publish partial data.
    {
        Fixture f(dir + "/reset-race");
        buildTwoChunks(f);
        check(f.manager->registerChunk(f.key0, f.tree).success &&
                  f.manager->registerChunk(f.key1, f.tree).success &&
                  f.manager->requestSave(f.key0).success &&
                  f.waitFor([&] {
                      ChunkResidencyRecord r;
                      return f.manager->record(f.key0, r) &&
                             r.durability ==
                                 ChunkDurabilityState::CleanPersisted;
                  }),
              "prepare page-in/reset race");
        check(f.manager->pageOut(f.key0).success, "page-out before reset race");
        check(f.manager->requestPageIn(f.key0, ChunkPriority::High).success,
              "page-in requested before reset");
        f.tree->reset();
        (void)f.waitFor([&] {
            ChunkResidencyRecord r;
            return f.manager->record(f.key0, r) &&
                   r.residency == ChunkResidencyState::Failed &&
                   !r.loadInFlight;
        }, 200);
        ChunkResidencyRecord r;
        check(f.manager->record(f.key0, r) &&
                  r.residency != ChunkResidencyState::Resident &&
                  r.logicalResidentBytes == 0u,
              "tree reset invalidates in-flight page-in");
        ChunkSnapshot absent;
        check(!f.capture(f.key0, absent),
              "reset race never attaches partial subtree");
        check(f.store->hasChunkFile(f.key0),
              "reset race leaves durable file intact");
    }
    // Pending work cancellation on layer/tree removal and shutdown joins.
    {
        Fixture f(dir + "/unregister");
        buildTwoChunks(f);
        check(f.manager->registerChunk(f.key0, f.tree).success &&
                  f.manager->registerChunk(f.key1, f.tree).success &&
                  f.manager->requestSave(f.key0).success &&
                  f.waitFor([&] {
                      ChunkResidencyRecord r;
                      return f.manager->record(f.key0, r) &&
                             r.durability ==
                                 ChunkDurabilityState::CleanPersisted;
                  }),
              "prepare pending page-in for removal");
        check(f.manager->pageOut(f.key0).success, "page-out before removal");
        check(f.manager->requestSave(f.key1, ChunkPriority::Prefetch).success,
              "queue pending save before removal");
        check(f.manager->requestPageIn(f.key0, ChunkPriority::High).success,
              "pending page-in before removal");
        f.manager->unregisterTree(*f.tree);
        check(f.manager->records().empty(),
              "unregisterTree removes all scene-local chunk records");
        ChunkResult after = f.manager->processCompletions();
        check(after.success, "completions after removal are safely discarded");
        f.manager->shutdown();
        check(!f.manager->running() &&
                  !f.manager->processCompletions().success,
              "shutdown joins workers and rejects further work");
        f.manager->shutdown(); // idempotent
        check(f.manager->records().empty(),
              "shutdown leaves no managed records");
    }
}

void testMissingParentAnchorPageIn(const std::string& dir) {
    Fixture first(dir + "/no-parent-first");
    applyBox(*first.tree, glm::vec3(4.0f, 4.0f, 4.0f), 1.4f, 0.5f, 1);
    check(first.manager->registerChunk(first.key0, first.tree).success &&
              first.manager->requestSave(first.key0).success &&
              first.waitFor([&] {
                  ChunkResidencyRecord r;
                  return first.manager->record(first.key0, r) &&
                         r.durability ==
                             ChunkDurabilityState::CleanPersisted;
              }) &&
              first.manager->pageOut(first.key0).success,
          "prepare persisted chunk for missing-anchor test");
    first.manager->shutdown();
    first.manager.reset();
    first.tree.reset();
    first.store.reset();

    std::unique_ptr<ChunkStore> unique;
    check(ChunkStore::open(first.root + "/store", unique).success,
          "reopen store for missing-anchor test");
    std::shared_ptr<ChunkStore> store(std::move(unique));
    MemoryBudgetController controller(budgetConfig(64ull * kMiB));
    auto tree = std::make_shared<Octree>(BoundingCube(glm::vec3(0.0f), 32.0f),
                                        8.0f, &controller);
    ChunkResidencyConfig config;
    config.enabled = true;
    config.store = store;
    config.pager.codec.maxSnapshotBytes = 1ull << 20;
    config.pager.codec.maxUncompressedBytes = 1ull << 20;
    config.pager.codec.maxStoredBytes = 2ull << 20;
    config.pager.maxSaveScratchBytes = 8ull << 20;
    config.pager.maxLoadScratchBytes = 8ull << 20;
    ChunkResidencyManager manager(store, &controller, config);
    check(manager.init().success, "missing-anchor manager init");
    TestGate gate;
    manager.setExternalConsumerGate(&gate);
    check(manager.registerChunk(first.key0, tree).success,
          "register persisted chunk with missing parent anchor");
    check(manager.requestPageIn(first.key0, ChunkPriority::High).success,
          "request page-in with missing parent anchor");
    check(waitUntil([&] {
              (void)manager.processCompletions();
              ChunkResidencyRecord r;
              return manager.record(first.key0, r) && !r.loadInFlight &&
                     r.residency != ChunkResidencyState::Loading;
          }),
          "missing parent anchor page-in fails without hanging");
    ChunkResidencyRecord r;
    check(manager.record(first.key0, r) &&
              (r.residency == ChunkResidencyState::PagedOut ||
               r.residency == ChunkResidencyState::Failed) &&
              r.logicalResidentBytes == 0u,
          "missing parent anchor leaves chunk absent/retryable");
    ChunkSnapshot absent;
    ChunkResult capture = ChunkSnapshotBuilder::captureOctree(
        *tree, first.key0, glm::vec3(0.0f), 8.0f, 1, config.pager.codec,
        absent);
    check(!capture.success, "missing parent anchor publishes no subtree");
    check(store->hasChunkFile(first.key0),
          "missing parent anchor leaves persisted file intact");
    manager.shutdown();
}


void testScratchAdmissionRetryAndSingleOwner(const std::string& dir) {
    Fixture f(dir + "/scratch");
    buildTwoChunks(f);
    check(f.manager->registerChunk(f.key0, f.tree).success,
          "register scratch-test chunk");
    // Deny transient scratch admission; live authoritative chunk must remain
    // resident and retryable, with no page-out permitted.
    f.controller.setSubsystemBudget(MemorySubsystem::Streaming, 1u);
    check(f.manager->requestSave(f.key0).success,
          "request save under scratch-denied budget");
    check(waitUntil([&] {
              return f.manager->pager().diagnostics().scratchAdmissionFailures >
                     0u;
          }, 2000),
          "scratch admission failure is observed and deferred");
    ChunkResidencyRecord r;
    check(f.manager->record(f.key0, r) &&
              r.residency == ChunkResidencyState::Resident &&
              r.saveInFlight && r.durability == ChunkDurabilityState::Saving,
          "scratch denial keeps authoritative chunk resident/saving");
    ChunkSnapshot still;
    check(f.capture(f.key0, still), "scratch denial preserves live subtree");
    f.controller.setSubsystemBudget(MemorySubsystem::Streaming, 0u);
    check(f.waitFor([&] {
              ChunkResidencyRecord record;
              return f.manager->record(f.key0, record) &&
                     record.durability ==
                         ChunkDurabilityState::CleanPersisted &&
                     !record.saveInFlight;
          }, 5000),
          "deferred save resumes after scratch budget recovery");
    const MemoryAccountingSnapshot snapshot = f.controller.snapshot();
    check(snapshot.pendingAdmissionBytes == 0u &&
              snapshot.categories[static_cast<std::size_t>(
                                      MemoryCategory::Transient)]
                      .usage.allocatedBytes == 0u &&
              snapshot.categories[static_cast<std::size_t>(
                                      MemoryCategory::AuthoritativeWorld)]
                      .usage.allocatedBytes ==
                  f.tree->memoryStats().reservedBytes,
          "scratch admission and release keep authoritative/transient exact");

    // A second independent manager cannot own the same octree owner.
    ChunkResidencyConfig config = f.config;
    ChunkResidencyManager second(f.store, &f.controller, config);
    check(second.init().success, "second manager init");
    ChunkResult duplicate = second.registerChunk(f.key0, f.tree);
    check(!duplicate.success &&
              duplicate.error.code == ChunkErrorCode::AlreadyRegistered,
          "second manager rejects an octree owned by another manager");
    second.shutdown();
}


void testNewReaderRejectedDuringUnloading(const std::string& dir) {
    Fixture f(dir + "/unloading");
    buildTwoChunks(f);
    check(f.manager->registerChunk(f.key0, f.tree).success &&
              f.manager->requestSave(f.key0).success &&
              f.waitFor([&] {
                  ChunkResidencyRecord r;
                  return f.manager->record(f.key0, r) &&
                         r.durability == ChunkDurabilityState::CleanPersisted;
              }),
          "prepare chunk for unloading gate test");
    ProbeGate probe(*f.manager, f.key0);
    f.manager->setExternalConsumerGate(&probe);
    probe.allowed = false;
    ChunkPageOutRefusalReason reason = ChunkPageOutRefusalReason::None;
    check(!f.manager->pageOut(f.key0, &reason).success &&
              reason == ChunkPageOutRefusalReason::ExternalConsumerNotQuiescent,
          "probe gate refusal aborts page-out");
    check(!probe.pinAcquired && !probe.leaseAcquired && !probe.readerAcquired,
          "new readers cannot acquire guards while chunk is Unloading");
    ChunkResidencyRecord r;
    check(f.manager->record(f.key0, r) &&
              r.residency == ChunkResidencyState::Resident &&
              r.pinCount == 0u && r.activeUsers == 0u && r.readerCount == 0u,
          "aborted page-out restores Resident with no lingering guards");
    probe.allowed = true;
    check(f.manager->pageOut(f.key0).success &&
              !probe.pinAcquired && !probe.leaseAcquired && !probe.readerAcquired,
          "approved page-out still rejects reader acquisition during Unloading");
    check(f.manager->record(f.key0, r) &&
              r.residency == ChunkResidencyState::PagedOut,
          "chunk is PagedOut after approved detach");
    ChunkResidencyPin latePin(*f.manager, f.key0);
    ChunkResidencyLease lateLease(*f.manager, f.key0);
    check(!latePin.valid() && !lateLease.valid(),
          "paged-out chunk cannot acquire resident guards");
}


void testEditRaceWithPageOut(const std::string& dir) {
    Fixture f(dir + "/edit-race");
    applyBox(*f.tree, glm::vec3(4.0f, 4.0f, 4.0f), 1.4f, 0.5f, 1);
    check(f.manager->registerChunk(f.key0, f.tree).success &&
              f.manager->requestSave(f.key0).success &&
              f.waitFor([&] {
                  ChunkResidencyRecord r;
                  return f.manager->record(f.key0, r) &&
                         r.durability == ChunkDurabilityState::CleanPersisted;
              }),
          "prepare clean chunk for edit/page-out race");
    EditingGate gate(*f.tree, f.key0);
    f.manager->setExternalConsumerGate(&gate);
    ChunkPageOutRefusalReason reason = ChunkPageOutRefusalReason::None;
    ChunkResult out = f.manager->pageOut(f.key0, &reason);
    check(!out.success &&
              (reason == ChunkPageOutRefusalReason::Dirty ||
               reason == ChunkPageOutRefusalReason::PersistedRevisionMismatch),
          "newer edit racing page-out aborts detach");
    ChunkResidencyRecord r;
    check(f.manager->record(f.key0, r) &&
              r.residency == ChunkResidencyState::Resident && r.dirty &&
              r.currentRevision > r.persistedRevision &&
              r.pinCount == 0u && r.activeUsers == 0u && r.readerCount == 0u,
          "aborted edit-race page-out restores resident edited state");
    ChunkSnapshot edited;
    check(f.capture(f.key0, edited) && edited.revision == 1u,
          "edited subtree remains live and captureable");
    check(f.manager->pageOut(f.key0, &reason).success == false,
          "dirty edited chunk still refuses page-out");
    check(f.manager->requestSave(f.key0, ChunkPriority::High).success &&
              f.waitFor([&] {
                  ChunkResidencyRecord record;
                  return f.manager->record(f.key0, record) &&
                         record.durability ==
                             ChunkDurabilityState::CleanPersisted &&
                         !record.dirty;
              }),
          "edited chunk can be saved and then paged out");
    check(f.manager->pageOut(f.key0, &reason).success &&
              reason == ChunkPageOutRefusalReason::None,
          "saved edited chunk pages out cleanly");
}

void testPayloadTargetedReclamation(const std::string& dir) {
    Fixture f(dir + "/payload");
    (void)f;
    OctreeNodePayloadPool pool;
    constexpr int kCount = 256 * 32; // 32 payload slabs
    std::vector<const OctreeNodePayload*> entries;
    entries.reserve(kCount);
    for (int i = 0; i < kCount; ++i) {
        OctreeNodePayload value;
        value.brushIndex = i;
        value.textureType = i % 11;
        value.data = glm::vec2(static_cast<float>(i) * 0.001f, 0.5f);
        for (int j = 0; j < 8; ++j)
            value.sdf[j] = static_cast<float>(i) * 0.01f + static_cast<float>(j);
        entries.push_back(pool.intern(value));
    }
    OctreeNodePayloadPoolStats stats = pool.stats();
    check(stats.activeSlabs == 32u && stats.uniquePayloads == kCount,
          "payload pool spans 32 slabs");
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < kCount; ++i)
        pool.release(entries[static_cast<std::size_t>(i)]);
    const double elapsedMs = std::chrono::duration<double, std::milli>(
                                 std::chrono::steady_clock::now() - start)
                                 .count();
    stats = pool.stats();
    check(stats.uniquePayloads == 0u && stats.liveSlots == 0u &&
              stats.activeSlabs == 0u && stats.reservedBytes == 0u &&
              stats.reclaimedSlabs == 32u && stats.bytesReclaimed > 0u,
          "large final-release batch reclaims every payload slab once");
    check(elapsedMs < 500.0,
          "targeted payload slab reclamation stays bounded in a large batch");
    std::printf("payload targeted reclamation: %d entries / 32 slabs %.3f ms\n",
                kCount, elapsedMs);
}


class AsyncGate : public ChunkExternalConsumerGate {
public:
    enum class BeginMode { Ready, Pending, Refused, Throw };
    enum class PollMode { Ready, Pending, Refused, Throw };

    bool acknowledgeQuiescent(const ChunkKey&, std::uint64_t,
                              std::string*) override {
        return false;
    }
    ChunkQuiescenceStatus beginPageOut(
        const ChunkQuiescenceRequest& request, std::uint64_t* outTicket,
        std::string* reason,
        ChunkPageOutRefusalReason* outRefusal) override {
        ++beginCalls;
        lastRequest = request;
        if (outTicket != nullptr) *outTicket = ticket;
        if (mode == BeginMode::Throw) throw std::runtime_error("begin throws");
        if (mode == BeginMode::Refused) {
            if (reason != nullptr) *reason = "async gate refused";
            if (outRefusal != nullptr)
                *outRefusal = ChunkPageOutRefusalReason::
                    ExternalConsumerNotQuiescent;
            return ChunkQuiescenceStatus::Refused;
        }
        if (mode == BeginMode::Pending) {
            if (reason != nullptr) *reason = "async gate pending";
            return ChunkQuiescenceStatus::Pending;
        }
        if (reason != nullptr) *reason = "async gate ready";
        return ChunkQuiescenceStatus::Ready;
    }
    ChunkQuiescenceStatus pollPageOut(
        std::uint64_t ticketIn, const ChunkQuiescenceRequest& request,
        std::string* reason,
        ChunkPageOutRefusalReason* outRefusal) override {
        ++pollCalls;
        lastPolledTicket = ticketIn;
        lastPolledRequest = request;
        if (pollMode == PollMode::Throw) throw std::runtime_error("poll throws");
        if (pollMode == PollMode::Refused) {
            if (reason != nullptr) *reason = "async gate later refused";
            if (outRefusal != nullptr)
                *outRefusal = ChunkPageOutRefusalReason::
                    ExternalConsumerNotQuiescent;
            return ChunkQuiescenceStatus::Refused;
        }
        if (pollMode == PollMode::Pending) {
            if (reason != nullptr) *reason = "async gate still pending";
            return ChunkQuiescenceStatus::Pending;
        }
        if (reason != nullptr) *reason = "async gate ready later";
        return ChunkQuiescenceStatus::Ready;
    }
    void cancelPageOut(std::uint64_t ticketIn,
                       const ChunkQuiescenceRequest& request) override {
        ++cancelCalls;
        lastCancelledTicket = ticketIn;
        lastCancelledKey = request.key;
    }
    void onPageOutCommitted(
        std::uint64_t ticketIn,
        const ChunkQuiescenceRequest& request) override {
        ++commitCalls;
        lastCommittedRequest = request;
        lastCommittedTicket = ticketIn;
    }
    void setPollMode(PollMode next) { pollMode = next; }

    BeginMode mode = BeginMode::Ready;
    PollMode pollMode = PollMode::Ready;
    std::uint64_t ticket = 77;
    std::uint64_t lastPolledTicket = 0;
    std::uint64_t lastCancelledTicket = 0;
    std::uint64_t lastCommittedTicket = 0;
    ChunkQuiescenceRequest lastRequest;
    ChunkQuiescenceRequest lastPolledRequest;
    ChunkQuiescenceRequest lastCommittedRequest;
    ChunkKey lastCancelledKey;
    int beginCalls = 0;
    int pollCalls = 0;
    int cancelCalls = 0;
    int commitCalls = 0;
};

void prepareCleanPersisted(Fixture& f) {
    buildTwoChunks(f);
    check(f.manager->registerChunk(f.key0, f.tree).success &&
              f.manager->registerChunk(f.key1, f.tree).success &&
              f.manager->requestSave(f.key0).success &&
              f.waitFor([&] {
                  ChunkResidencyRecord r;
                  return f.manager->record(f.key0, r) &&
                         r.durability == ChunkDurabilityState::CleanPersisted;
              }),
          "prepare clean persisted chunk for async page-out");
}

void testAsyncGatePendingReadyAndEvents(const std::string& dir) {
    Fixture f(dir + "/async-ready");
    prepareCleanPersisted(f);
    AsyncGate gate;
    gate.mode = AsyncGate::BeginMode::Pending;
    gate.setPollMode(AsyncGate::PollMode::Pending);
    f.manager->setExternalConsumerGate(&gate);
    std::uint64_t requestId = 0;
    check(f.manager->requestPageOut(f.key0, &requestId).success &&
              requestId != 0u && gate.beginCalls == 1,
          "async request reserves and calls beginPageOut once");
    check(gate.lastRequest.key == f.key0 &&
              gate.lastRequest.generation == 1u &&
              gate.lastRequest.treeGeneration > 0u,
          "request descriptor carries key/residency/tree generations");
    ChunkResidencyRecord r;
    ChunkResidencyDiagnostics diag = f.manager->diagnostics();
    check(f.manager->record(f.key0, r) &&
              r.residency == ChunkResidencyState::Unloading &&
              r.pendingDetach && r.pendingPageOutRequestId == requestId &&
              r.pendingPageOutPhase == ChunkPageOutPhase::Preparing &&
              r.pendingGateTicket == gate.ticket &&
              diag.pendingPageOutRequests == 1u &&
              diag.pendingPageOutPreparing == 1u,
          "pending request retains Unloading/Preparing and diagnostics");
    check(f.listener.count(ChunkLifecycleEvent::Kind::PageOutRequested) == 1u,
          "PageOutRequested emitted exactly once on reservation");
    MemoryRegionResidency::RegionRecord region;
    check(f.controller.regionResidency().find(
              ChunkResidencyManager::regionIdForKey(f.key0), region) &&
              region.pagingOut,
          "Task 27 region marks pagingOut while pending");
    ChunkResidencyPin blockedPin(*f.manager, f.key0);
    ChunkResidencyLease blockedLease(*f.manager, f.key0);
    ChunkResidencyLease blockedReader(*f.manager, f.key0, true);
    check(!blockedPin.valid() && !blockedLease.valid() &&
              !blockedReader.valid(),
          "pending Unloading blocks new pins/leases/readers");

    check(f.manager->processPageOutRequests(4).success &&
              gate.pollCalls >= 1 && f.manager->record(f.key0, r) &&
              r.residency == ChunkResidencyState::Unloading &&
              r.pendingPageOutPhase == ChunkPageOutPhase::Preparing,
          "bounded poll keeps pending reservation");

    gate.setPollMode(AsyncGate::PollMode::Ready);
    check(f.manager->processPageOutRequests(4).success,
          "poll accepts gate readiness");
    check(f.manager->record(f.key0, r) &&
              r.residency == ChunkResidencyState::PagedOut &&
              !r.pendingDetach && r.pendingPageOutRequestId == 0u &&
              r.generation >= 2u && !blockedPin.valid(),
          "Ready performs transactional detach and clears pending");
    check(gate.commitCalls == 1 && gate.lastCommittedTicket == gate.ticket &&
              gate.lastCommittedRequest.requestId == requestId,
          "gate commit hook invoked once with ticket/request");
    check(f.listener.count(ChunkLifecycleEvent::Kind::PageOutRequested) == 1u &&
              f.listener.count(ChunkLifecycleEvent::Kind::PageOutCompleted) ==
                  1u &&
              f.listener.count(ChunkLifecycleEvent::Kind::PageOutAborted) ==
                  0u,
          "exactly one requested and completed terminal event");
    diag = f.manager->diagnostics();
    check(diag.pendingPageOutRequests == 0u &&
              diag.pendingPageOutGatePolls >= 1u,
          "diagnostics clear pending after completion");
    f.manager->setExternalConsumerGate(nullptr);
}

void testAsyncGateRefusedThrowCancelAndReset(const std::string& dir) {
    {
        Fixture f(dir + "/async-refused");
        prepareCleanPersisted(f);
        AsyncGate gate;
        gate.mode = AsyncGate::BeginMode::Pending;
        gate.setPollMode(AsyncGate::PollMode::Refused);
        f.manager->setExternalConsumerGate(&gate);
        std::uint64_t id = 0;
        check(f.manager->requestPageOut(f.key0, &id).success,
              "pending request accepted before later refusal");
        check(f.manager->processPageOutRequests(2).success,
              "refused poll processed without throwing");
        ChunkResidencyRecord r;
        check(f.manager->record(f.key0, r) &&
                  r.residency == ChunkResidencyState::Resident &&
                  r.lastPageOutRefusal ==
                      ChunkPageOutRefusalReason::ExternalConsumerNotQuiescent &&
                  f.listener.count(ChunkLifecycleEvent::Kind::PageOutAborted) ==
                      1u,
              "pending then refused restores Resident with typed reason/event");
        check(gate.cancelCalls == 1,
              "refused pending request cancels provider ticket");
        MemoryRegionResidency::RegionRecord region;
        check(f.controller.regionResidency().find(
                  ChunkResidencyManager::regionIdForKey(f.key0), region) &&
                  !region.pagingOut &&
                  region.state == MemoryRegionResidency::RegionState::Resident,
              "Task 27 region aborts pagingOut on refusal");
        f.manager->setExternalConsumerGate(nullptr);
    }
    {
        Fixture f(dir + "/async-throw");
        prepareCleanPersisted(f);
        AsyncGate gate;
        gate.mode = AsyncGate::BeginMode::Throw;
        f.manager->setExternalConsumerGate(&gate);
        ChunkPageOutRefusalReason reason = ChunkPageOutRefusalReason::None;
        check(!f.manager->pageOut(f.key0, &reason).success &&
                  reason ==
                      ChunkPageOutRefusalReason::ExternalConsumerUnavailable,
              "gate exception maps to typed consumer-unavailable refusal");
        ChunkResidencyRecord r;
        check(f.manager->record(f.key0, r) &&
                  r.residency == ChunkResidencyState::Resident,
              "gate exception leaves authoritative chunk resident");
        f.manager->setExternalConsumerGate(nullptr);
    }
    {
        Fixture f(dir + "/async-cancel");
        prepareCleanPersisted(f);
        AsyncGate gate;
        gate.mode = AsyncGate::BeginMode::Pending;
        gate.setPollMode(AsyncGate::PollMode::Pending);
        f.manager->setExternalConsumerGate(&gate);
        std::uint64_t id = 0;
        check(f.manager->requestPageOut(f.key0, &id).success,
              "pending request for explicit cancellation");
        check(f.manager->cancelPageOutRequest(id).success &&
                  gate.cancelCalls == 1 &&
                  gate.lastCancelledTicket == gate.ticket,
              "cancel invokes provider cancellation outside locks");
        ChunkResidencyRecord r;
        check(f.manager->record(f.key0, r) &&
                  r.residency == ChunkResidencyState::Resident &&
                  !r.pendingDetach && r.pendingPageOutRequestId == 0u &&
                  r.lastPageOutRefusal ==
                      ChunkPageOutRefusalReason::PageOutCancelled &&
                  f.listener.count(ChunkLifecycleEvent::Kind::PageOutAborted) ==
                      1u,
              "cancel restores Resident with PageOutCancelled terminal event");
        check(!f.manager->cancelPageOutRequest(id).success,
              "second cancellation returns unknown request failure");
        f.manager->setExternalConsumerGate(nullptr);
    }
    {
        Fixture f(dir + "/async-reset");
        prepareCleanPersisted(f);
        AsyncGate gate;
        gate.mode = AsyncGate::BeginMode::Pending;
        gate.setPollMode(AsyncGate::PollMode::Pending);
        f.manager->setExternalConsumerGate(&gate);
        std::uint64_t id = 0;
        check(f.manager->requestPageOut(f.key0, &id).success,
              "pending request before tree reset");
        f.tree->reset();
        ChunkResidencyRecord r;
        ChunkResidencyDiagnostics diag = f.manager->diagnostics();
        check(gate.cancelCalls == 1 && f.manager->record(f.key0, r) &&
                  r.residency == ChunkResidencyState::Failed &&
                  !r.pendingDetach && diag.pendingPageOutRequests == 0u &&
                  diag.pendingPageOutResetCancellations == 1u,
              "tree reset cancels provider ticket and clears pending state");
        f.manager->setExternalConsumerGate(nullptr);
    }
    {
        Fixture f(dir + "/async-unregister");
        prepareCleanPersisted(f);
        AsyncGate gate;
        gate.mode = AsyncGate::BeginMode::Pending;
        gate.setPollMode(AsyncGate::PollMode::Pending);
        f.manager->setExternalConsumerGate(&gate);
        std::uint64_t id = 0;
        check(f.manager->requestPageOut(f.key0, &id).success &&
                  f.manager->unregisterChunk(f.key0).success &&
                  gate.cancelCalls == 1,
              "unregister while pending cancels ticket and removes chunk");
        ChunkResidencyRecord r;
        check(!f.manager->record(f.key0, r),
              "unregistered chunk no longer has pending record");
        f.manager->setExternalConsumerGate(nullptr);
    }
    {
        Fixture f(dir + "/async-shutdown");
        prepareCleanPersisted(f);
        AsyncGate gate;
        gate.mode = AsyncGate::BeginMode::Pending;
        gate.setPollMode(AsyncGate::PollMode::Pending);
        f.manager->setExternalConsumerGate(&gate);
        std::uint64_t id = 0;
        check(f.manager->requestPageOut(f.key0, &id).success,
              "pending request before shutdown");
        f.manager->shutdown();
        check(gate.cancelCalls == 1 && f.manager->records().empty(),
              "shutdown cancels provider ticket and clears records");
        f.manager->setExternalConsumerGate(nullptr);
    }
}

void testAsyncGateTreeMutationAndHeaderFailure(const std::string& dir) {
    {
        Fixture f(dir + "/async-mutation");
        prepareCleanPersisted(f);
        AsyncGate gate;
        gate.mode = AsyncGate::BeginMode::Pending;
        gate.setPollMode(AsyncGate::PollMode::Pending);
        f.manager->setExternalConsumerGate(&gate);
        std::uint64_t id = 0;
        check(f.manager->requestPageOut(f.key0, &id).success,
              "pending request before tree mutation");
        applyBox(*f.tree, glm::vec3(6.0f, 6.0f, 6.0f), 2.0f, 0.5f, 3);
        gate.setPollMode(AsyncGate::PollMode::Ready);
        (void)f.manager->processPageOutRequests(2);
        ChunkResidencyRecord r;
        check(f.manager->record(f.key0, r) &&
                  r.residency == ChunkResidencyState::Resident &&
                  (r.lastPageOutRefusal == ChunkPageOutRefusalReason::Dirty ||
                   r.lastPageOutRefusal ==
                       ChunkPageOutRefusalReason::StaleGeneration),
              "mutation while waiting prevents stale completion");
        f.manager->setExternalConsumerGate(nullptr);
    }
    {
        Fixture f(dir + "/async-header");
        prepareCleanPersisted(f);
        AsyncGate gate;
        gate.mode = AsyncGate::BeginMode::Pending;
        f.manager->setExternalConsumerGate(&gate);
        std::remove(f.store->chunkPath(f.key0).c_str());
        ChunkPageOutRefusalReason reason = ChunkPageOutRefusalReason::None;
        check(!f.manager->pageOut(f.key0, &reason).success &&
                  reason == ChunkPageOutRefusalReason::NotPersisted &&
                  gate.beginCalls == 0,
              "missing header refuses before provider work");
        ChunkResidencyRecord r;
        check(f.manager->record(f.key0, r) &&
                  r.residency == ChunkResidencyState::Resident &&
                  !r.pendingDetach && gate.cancelCalls == 0,
              "header failure restores Resident with no provider ticket");
        f.manager->setExternalConsumerGate(nullptr);
    }
    {
        Fixture f(dir + "/async-served");
        prepareCleanPersisted(f);
        AsyncGate gate;
        gate.mode = AsyncGate::BeginMode::Refused;
        f.manager->setExternalConsumerGate(&gate);
        ChunkPageOutRefusalReason reason = ChunkPageOutRefusalReason::None;
        check(!f.manager->pageOut(f.key0, &reason).success &&
                  reason == ChunkPageOutRefusalReason::ExternalConsumerNotQuiescent,
              "immediate async refusal restores Resident");
        f.manager->setExternalConsumerGate(nullptr);
    }
}

} // namespace

int main() {
    testSavePageOutPageInExact("part1");
    testMutationRevisionsAndNoOp("part2");
    testFailedSaveAndCancelledLoad("part3");
    testSharedSlabAndDenseReclamation("part4");
    testPageInDenialRollback("part5");
    testRootRefusalAndMismatchCorruption("part6");
    testReopenStorePageIn("part7");
    testTask27PressurePolicyAndScratch("part8");
    testNormalDistancePolicy("part9");
    testRegionalStatePreservation("part10");
    testConcurrentEditingAndRepeatedPaging("part11");
    testResetRaceAndUnregisterLifecycle("part12");
    testMissingParentAnchorPageIn("part13");
    testScratchAdmissionRetryAndSingleOwner("part14");
    testNewReaderRejectedDuringUnloading("part15");
    testEditRaceWithPageOut("part16");
    testPayloadTargetedReclamation("part17");
    testAsyncGatePendingReadyAndEvents("part18");
    testAsyncGateRefusedThrowCancelAndReset("part19");
    testAsyncGateTreeMutationAndHeaderFailure("part20");
    std::printf("persistence_aware_chunk_residency_test: %d checks, %d failures\n",
                checks, failures);
    return failures == 0 ? 0 : 1;
}
