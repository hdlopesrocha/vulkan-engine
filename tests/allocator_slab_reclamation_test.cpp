// CPU-only acceptance tests for Phase 3 Option A stable-slab reclamation:
// Allocator<T>, OctreeAllocator node/child allocators,
// OctreeNodePayloadPool, object lifetime, stale-index rejection, concurrent
// alloc/dealloc/reclaim and Task 27 accounting.
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/math/geometry/Vertex.hpp"
#include "src/core/memory/MemoryAccountingSnapshot.hpp"
#include "src/core/memory/MemoryAllocationOutcome.hpp"
#include "src/core/memory/MemoryBudgetConfig.hpp"
#include "src/core/memory/MemoryBudgetController.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/octree/Allocator.hpp"
#include "src/geometry/octree/AllocatorStats.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeAllocator.hpp"
#include "src/geometry/octree/OctreeFile.hpp"
#include "src/geometry/octree/OctreeNode.hpp"
#include "src/geometry/octree/OctreeNodePayload.hpp"
#include "src/geometry/octree/OctreeNodePayloadPool.hpp"
#include "src/geometry/octree/Simplifier.hpp"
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

template <typename Fn>
bool throwsRuntimeError(Fn&& fn) {
    try {
        fn();
    } catch (const std::runtime_error&) {
        return true;
    } catch (...) {
    }
    return false;
}

MemoryBudgetConfig testConfig(std::uint64_t budgetBytes) {
    MemoryBudgetConfig config;
    config.cpuBudgetBytes = budgetBytes;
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

struct TrackedObject {
    inline static std::atomic<int> constructed{0};
    inline static std::atomic<int> destroyed{0};
    int value = -1;
    TrackedObject() { constructed.fetch_add(1, std::memory_order_relaxed); }
    explicit TrackedObject(int v)
        : value(v) { constructed.fetch_add(1, std::memory_order_relaxed); }
    TrackedObject(const TrackedObject& other)
        : value(other.value) { constructed.fetch_add(1, std::memory_order_relaxed); }
    TrackedObject& operator=(const TrackedObject&) = default;
    ~TrackedObject() { destroyed.fetch_add(1, std::memory_order_relaxed); }
    static void resetCounts() {
        constructed.store(0, std::memory_order_relaxed);
        destroyed.store(0, std::memory_order_relaxed);
    }
};

void testAllocatorStableSlabsAndReuse() {
    TrackedObject::resetCounts();
    Allocator<TrackedObject> allocator(4);
    std::vector<TrackedObject*> objects;
    std::vector<uint> indices;
    objects.reserve(10);
    indices.reserve(10);
    for (int i = 0; i < 10; ++i) {
        TrackedObject* object = allocator.emplace(i);
        check(object != nullptr, "allocator emplace succeeds");
        if (!object) continue;
        objects.push_back(object);
        indices.push_back(allocator.getIndex(object));
    }
    check(objects.size() == 10u, "allocated ten objects across three slabs");
    check(TrackedObject::constructed.load() == 10,
          "each allocated slot constructs exactly one object");
    AllocatorStats stats = allocator.stats();
    check(stats.activeSlabs == 3u && stats.capacitySlots == 12u &&
              stats.liveSlots == 10u && stats.freeSlots == 2u &&
              stats.reservedBytes == 3u * 4u * sizeof(TrackedObject) &&
              stats.liveBytes == 10u * sizeof(TrackedObject),
          "allocator reports stable slab capacity and live bytes");
    for (std::size_t i = 0; i < objects.size(); ++i) {
        check(indices[i] / 4u < 3u &&
                  allocator.getFromIndex(indices[i]) == objects[i] &&
                  allocator.getIndex(allocator.getFromIndex(indices[i])) ==
                      indices[i],
              "index/blockSize mapping resolves live allocations");
    }
    check(objects[0]->value == 0 && objects[9]->value == 9,
          "emplace forwards constructor arguments");

    // Free one object only: its slab is still occupied; no reclamation.
    TrackedObject* freedInSlab1 = objects[5];
    allocator.deallocate(freedInSlab1);
    check(allocator.reclaimEmptySlabs() == 0u &&
              allocator.stats().activeSlabs == 3u &&
              allocator.stats().reservedBytes ==
                  3u * 4u * sizeof(TrackedObject) &&
              allocator.stats().emptySlabs == 0u,
          "partial slab is not reclaimed");
    check(throwsRuntimeError([&] { allocator.deallocate(freedInSlab1); }),
          "double deallocate is rejected");
    check(throwsRuntimeError([&] { allocator.getIndex(freedInSlab1); }),
          "getIndex rejects a freed slot");
    check(throwsRuntimeError([&] { allocator.getFromIndex(indices[5]); }),
          "getFromIndex rejects a deallocated slot");

    // Free every object in slab 0 (indices 0..3), leaving other slabs live.
    for (int i = 0; i < 4; ++i) {
        allocator.deallocate(objects[static_cast<std::size_t>(i)]);
    }
    stats = allocator.stats();
    check(stats.emptySlabs == 1u && stats.activeSlabs == 3u &&
              stats.reservedBytes == 3u * 4u * sizeof(TrackedObject),
          "zero-live slab becomes eligible without shifting other slabs");
    const std::size_t reclaimed = allocator.reclaimEmptySlabs();
    stats = allocator.stats();
    check(reclaimed == 1u && stats.activeSlabs == 2u &&
              stats.capacitySlots == 8u && stats.tableSlots == 3u &&
              stats.reservedBytes == 2u * 4u * sizeof(TrackedObject) &&
              stats.bytesReclaimed == 4u * sizeof(TrackedObject) &&
              stats.reclaimedSlabs == 1u && stats.emptySlabs == 0u,
          "empty slab is released and its table slot stays as a hole");
    check(allocator.freeSlots() == 3u,
          "reclaimed slab's free slots are removed from freeList");
    // Surviving indices/objects in other slabs remain valid and addresses
    // unchanged after reclaiming slab 0.
    for (std::size_t i : {4u, 6u, 7u, 8u, 9u}) {
        check(allocator.getFromIndex(indices[i]) == objects[i] &&
                  objects[i]->value == static_cast<int>(i) &&
                  allocator.getIndex(objects[i]) == indices[i],
              "live objects keep stable indices across slab reclamation");
    }
    // Released slab indices are stale and rejected while the slot is a hole.
    check(throwsRuntimeError([&] { allocator.getFromIndex(0u); }) &&
              throwsRuntimeError([&] { allocator.getFromIndex(2u); }),
          "stale indices into a released slab are rejected");
    check(throwsRuntimeError([&] {
              TrackedObject* nodes[8] = {};
              uint childIndices[8] = {0u, UINT_MAX, UINT_MAX, UINT_MAX,
                                      UINT_MAX, UINT_MAX, UINT_MAX, UINT_MAX};
              allocator.getFromIndices(nodes, childIndices);
          }),
          "getFromIndices rejects a stale slab index");
    check(throwsRuntimeError([&] { allocator.deallocate(objects[0]); }),
          "deallocate rejects a pointer into a released slab");

    // Fill the three remaining free slots, then force a new slab. It must reuse
    // the empty stable table slot 0 (indices 0..3) without moving slabs 1/2.
    TrackedObject* fillA = allocator.emplace(100);
    TrackedObject* fillB = allocator.emplace(101);
    TrackedObject* fillC = allocator.emplace(103);
    check(fillA && fillB && fillC && allocator.stats().activeSlabs == 2u,
          "free slots in live slabs are reused before new slab allocation");
    TrackedObject* reused = allocator.emplace(102);
    check(reused != nullptr, "new slab allocation reuses empty table slot");
    const uint reusedIndex = allocator.getIndex(reused);
    check(reusedIndex / 4u == 0u && allocator.stats().tableSlots == 3u &&
              allocator.stats().activeSlabs == 3u &&
              allocator.stats().capacitySlots == 12u,
          "reused slab preserves its original stable index range");
    check(allocator.getFromIndex(reusedIndex) == reused &&
              reused->value == 102,
          "reused slab slot resolves the new live object");

    // Cleanup every remaining live object, then reclaim all slabs.
    std::vector<TrackedObject*> remaining = {objects[4], objects[6], objects[7],
                                             objects[8], objects[9], fillA,
                                             fillB, fillC, reused};
    for (TrackedObject* object : remaining) {
        if (object) allocator.deallocate(object);
    }
    stats = allocator.stats();
    check(stats.liveSlots == 0u && stats.activeSlabs == 3u &&
              stats.emptySlabs == 3u && stats.freeSlots == 12u,
          "all remaining slabs become empty after final deallocations");
    check(allocator.reclaimEmptySlabs() == 3u,
          "reclaim releases every completely empty slab");
    stats = allocator.stats();
    check(stats.activeSlabs == 0u && stats.capacitySlots == 0u &&
              stats.reservedBytes == 0u && stats.liveBytes == 0u &&
              stats.freeSlots == 0u && stats.tableSlots == 3u,
          "all slab capacity and freeList entries are reclaimed");
    check(TrackedObject::constructed.load() == TrackedObject::destroyed.load(),
          "every allocated object is destroyed exactly once");

    // Invalid pointer detection.
    int stackValue = 0;
    auto invalid = reinterpret_cast<TrackedObject*>(&stackValue);
    check(throwsRuntimeError([&] { allocator.deallocate(invalid); }),
          "deallocate rejects pointers outside the allocator");
}

void testAllocatorResetAndDestructionLifetime() {
    TrackedObject::resetCounts();
    {
        Allocator<TrackedObject> allocator(4);
        std::vector<TrackedObject*> live;
        for (int i = 0; i < 6; ++i) live.push_back(allocator.emplace(i));
        check(allocator.stats().liveSlots == 6u &&
                  TrackedObject::constructed.load() == 6,
              "objects live before reset");
        allocator.reset();
        check(TrackedObject::destroyed.load() == 6 &&
                  allocator.stats().liveSlots == 0u &&
                  allocator.stats().activeSlabs == 0u &&
                  allocator.stats().reservedBytes == 0u &&
                  allocator.stats().reclaimedSlabs == 2u,
              "reset destroys live objects once and releases all slabs");
        TrackedObject* afterReset = allocator.emplace(7);
        check(afterReset != nullptr && afterReset->value == 7,
              "allocator remains usable after reset");
        // Leave afterReset live: destructor must destroy it once.
    }
    check(TrackedObject::constructed.load() == TrackedObject::destroyed.load(),
          "destructor destroys remaining live objects without double destroy");

    // Repeated allocations/reclaims must not leak or drift object counters.
    TrackedObject::resetCounts();
    {
        Allocator<TrackedObject> allocator(8);
        for (int cycle = 0; cycle < 40; ++cycle) {
            const int count = 1 + (cycle % 20);
            std::vector<TrackedObject*> batch;
            for (int i = 0; i < count; ++i)
                batch.push_back(allocator.emplace(i));
            allocator.reclaimEmptySlabs();
            for (TrackedObject* object : batch) allocator.deallocate(object);
            allocator.reclaimEmptySlabs();
            const AllocatorStats stats = allocator.stats();
            if (stats.liveSlots != 0u || stats.activeSlabs != 0u ||
                stats.reservedBytes != 0u || stats.freeSlots != 0u) {
                check(false, "repeated allocate/free/reclaim leaves zero state");
                break;
            }
        }
        check(allocator.stats().tableSlots >= 3u,
              "stable slab table keeps reusable slots across cycles");
    }
    check(TrackedObject::constructed.load() == TrackedObject::destroyed.load(),
          "repeated cycles construct and destroy equal numbers of objects");
}

void testOctreeAllocatorNodeAndChildReclamation() {
    MemoryBudgetController controller(testConfig(16ull * 1024ull * 1024ull));
    {
        OctreeAllocator allocator;
        allocator.setMemoryBudgetController(&controller);
        std::vector<OctreeNode*> nodes;
        std::vector<uint> nodeIndices;
        nodes.reserve(1500);
        nodeIndices.reserve(1500);
        for (int i = 0; i < 1500; ++i) {
            OctreeNode* node = allocator.allocate();
            check(node != nullptr, "octree node allocation succeeds");
            if (!node) break;
            node->init(Vertex(glm::vec3(0.0f), glm::vec3(0.0f),
                              glm::vec2(0.0f), 0));
            node->setBrush(i % 3);
            nodes.push_back(node);
            nodeIndices.push_back(allocator.getIndex(node));
        }
        check(nodes.size() == 1500u, "allocated 1500 octree nodes");
        OctreeMemoryStats stats = allocator.memoryStats();
        check(stats.nodeBlocks == 2u && stats.nodeCapacity == 2048u &&
                  stats.nodeLive == 1500u &&
                  stats.nodeReservedBytes == 2048u * sizeof(OctreeNode) &&
                  stats.reservedBytes ==
                      controller.snapshot().allocatedBytes,
              "node slabs and Task 27 accounting match");
        check(stats.payloadUnique >= 1u &&
                  stats.payloadLiveReferences == 1500u &&
                  stats.payloadActiveSlabs >= 1u,
              "payload sharing records one reference per node");

        // Allocate child blocks across two slabs and attach one to a node.
        std::vector<ChildBlock*> blocks;
        std::vector<uint> blockIndices;
        for (int i = 0; i < 1100; ++i) {
            ChildBlock* block = allocator.childAllocator.allocate();
            check(block != nullptr, "child block allocation succeeds");
            if (!block) break;
            block->init();
            blocks.push_back(block);
            blockIndices.push_back(allocator.childAllocator.getIndex(block));
        }
        check(blocks.size() == 1100u, "allocated 1100 child blocks");
        stats = allocator.memoryStats();
        check(stats.childBlocks == 2u && stats.childCapacity == 2048u &&
                  stats.childLive == 1100u,
              "child blocks span two stable slabs");

        // Free the completely occupied second child slab only (the first 1024
        // allocations fill slab 0; the last 76 fill slab 1).
        for (int i = 1024; i < 1100; ++i) {
            allocator.childAllocator.deallocate(blocks[static_cast<std::size_t>(i)]);
        }
        check(allocator.memoryStats().childEmptySlabs == 1u,
              "freed child slab is eligible for reclamation");
        // Reclaim through OctreeAllocator; live child indices remain valid.
        std::size_t reclaimed = allocator.reclaimEmptySlabs();
        stats = allocator.memoryStats();
        check(reclaimed >= 1u && stats.childBlocks == 1u &&
                  stats.childCapacity == 1024u && stats.childLive == 1024u &&
                  stats.childEmptySlabs == 0u &&
                  stats.childReclaimedBytes ==
                      1024u * sizeof(ChildBlock),
              "OctreeAllocator reclaims empty child slab");
        for (int i = 0; i < 1024; ++i) {
            const std::size_t idx = static_cast<std::size_t>(i);
            if (allocator.childAllocator.getFromIndex(blockIndices[idx]) !=
                blocks[idx]) {
                check(false, "surviving child-block index remains valid");
                break;
            }
        }
        check(throwsRuntimeError([&] {
                  allocator.childAllocator.getFromIndex(blockIndices[1024]);
              }),
              "stale child-block index into reclaimed slab is rejected");

        // Free the second node slab (last 476 allocations) and reclaim.
        for (int i = 1024; i < 1500; ++i) {
            allocator.deallocate(nodes[static_cast<std::size_t>(i)]);
        }
        reclaimed = allocator.reclaimEmptySlabs();
        stats = allocator.memoryStats();
        check(reclaimed >= 1u && stats.nodeBlocks == 1u &&
                  stats.nodeCapacity == 1024u && stats.nodeLive == 1024u &&
                  stats.payloadLiveReferences == 1024u &&
                  stats.reservedBytes == controller.snapshot().allocatedBytes &&
                  stats.liveBytes == controller.snapshot().usedBytes,
              "reclaiming empty node slab keeps live nodes and accounting exact");
        check(throwsRuntimeError([&] {
                  allocator.get(nodeIndices[1024]);
              }),
              "stale node index into reclaimed slab is rejected");
        for (int i = 0; i < 1024; ++i) {
            const std::size_t idx = static_cast<std::size_t>(i);
            if (allocator.get(nodeIndices[idx]) != nodes[idx]) {
                check(false, "surviving node index remains valid");
                break;
            }
        }

        // Clear child blocks and nodes, then reclaim every slab.
        for (int i = 0; i < 1024; ++i) {
            allocator.childAllocator.deallocate(blocks[static_cast<std::size_t>(i)]);
        }
        for (int i = 0; i < 1024; ++i) {
            allocator.deallocate(nodes[static_cast<std::size_t>(i)]);
        }
        allocator.reclaimEmptySlabs();
        stats = allocator.memoryStats();
        const MemoryAccountingSnapshot snapshot = controller.snapshot();
        check(stats.reservedBytes == 0u && stats.liveBytes == 0u &&
                  stats.activeSlabs == 0u && stats.payloadUnique == 0u &&
                  stats.payloadLiveReferences == 0u,
              "all node/child/payload slabs released after final frees");
        check(snapshot.allocatedBytes == 0u && snapshot.usedBytes == 0u &&
                  snapshot.cpuAllocatedBytes == 0u &&
                  snapshot.pendingAdmissionBytes == 0u,
              "Task 27 accounting returns to zero after allocator clears");
    }
    const MemoryAccountingSnapshot destroyed = controller.snapshot();
    check(destroyed.allocatedBytes == 0u && destroyed.usedBytes == 0u,
          "allocator destruction leaves no accounted bytes");
}

void testOctreeNodeChildLinksAndStaleIndices() {
    MemoryBudgetController controller(testConfig(8ull * 1024ull * 1024ull));
    OctreeAllocator allocator;
    allocator.setMemoryBudgetController(&controller);
    OctreeNode* parent = allocator.allocate();
    check(parent != nullptr, "parent node allocated");
    parent->init(Vertex(glm::vec3(0.0f), glm::vec3(0.0f), glm::vec2(0.0f), 0));
    OctreeNode* children[8] = {nullptr, nullptr, nullptr, nullptr,
                               nullptr, nullptr, nullptr, nullptr};
    children[0] = allocator.allocate();
    children[3] = allocator.allocate();
    children[3]->init(Vertex(glm::vec3(0.0f), glm::vec3(0.0f),
                             glm::vec2(0.0f), 0));
    check(children[0] && children[3] && parent->setChildren(allocator, children),
          "setChildren allocates child block and stores indices");
    OctreeNode* resolved[8] = {};
    parent->getChildren(allocator, resolved);
    check(resolved[0] == children[0] && resolved[3] == children[3] &&
              resolved[1] == nullptr,
          "child block indices resolve live children");
    const uint childIndex = allocator.getIndex(children[3]);
    ChildBlock* block = parent->getBlock(allocator);
    check(block != nullptr, "parent child block resolves");
    block->set(3, nullptr, allocator);
    allocator.deallocate(children[3]);
    check(throwsRuntimeError([&] { allocator.get(childIndex); }),
          "stale child pointer index is rejected after child deallocate");
    parent->clear(allocator, nullptr);
    allocator.deallocate(parent);
    allocator.reclaimEmptySlabs();
    check(allocator.memoryStats().reservedBytes == 0u,
          "child block and node slabs all reclaimed");
}

void testPayloadPoolSharingRefCountAndReclaim() {
    MemoryBudgetController controller(testConfig(16ull * 1024ull * 1024ull));
    {
        OctreeNodePayloadPool pool;
        pool.setMemoryAccount(&controller);
        std::vector<const OctreeNodePayload*> payloads;
        payloads.reserve(300);
        for (int i = 0; i < 300; ++i) {
            OctreeNodePayload value;
            value.brushIndex = i;
            value.textureType = i % 5;
            value.data = glm::vec2(static_cast<float>(i) * 0.01f, 0.5f);
            for (int j = 0; j < 8; ++j)
                value.sdf[j] = static_cast<float>(i) + 0.1f * static_cast<float>(j);
            const OctreeNodePayload* entry = pool.intern(value);
            check(entry != nullptr, "payload interning succeeds");
            payloads.push_back(entry);
        }
        OctreeNodePayloadPoolStats stats = pool.stats();
        check(stats.uniquePayloads == 300u && stats.liveReferences == 300u &&
                  stats.activeSlabs == 2u && stats.capacitySlots == 512u &&
                  stats.reservedBytes ==
                      2u * 256u * sizeof(OctreeNodePayload) &&
                  stats.usedBytes == 300u * sizeof(OctreeNodePayload) &&
                  stats.reservedBytes == controller.snapshot().allocatedBytes &&
                  stats.usedBytes == controller.snapshot().usedBytes,
              "payload pool reserves slab capacity and reports live payloads");
        // Re-intern one value: shared reference, no new unique entry.
        OctreeNodePayload duplicate;
        duplicate.brushIndex = 7;
        duplicate.textureType = 7 % 5;
        duplicate.data = glm::vec2(7.0f * 0.01f, 0.5f);
        for (int j = 0; j < 8; ++j)
            duplicate.sdf[j] = 7.0f + 0.1f * static_cast<float>(j);
        const OctreeNodePayload* shared = pool.intern(duplicate);
        check(shared == payloads[7], "payload equality shares canonical entry");
        stats = pool.stats();
        check(stats.uniquePayloads == 300u && stats.liveReferences == 301u &&
                  stats.reusableHits >= 1u,
              "shared payload increments reference count only");
        pool.release(shared);
        stats = pool.stats();
        check(stats.liveReferences == 300u && stats.uniquePayloads == 300u,
              "releasing one shared reference keeps payload alive");
        // Release the first 256 entries (all entries in slab 0).
        for (int i = 0; i < 256; ++i) pool.release(payloads[static_cast<std::size_t>(i)]);
        stats = pool.stats();
        check(stats.uniquePayloads == 44u && stats.liveReferences == 44u &&
                  stats.activeSlabs == 1u && stats.capacitySlots == 256u &&
                  stats.reservedBytes == 256u * sizeof(OctreeNodePayload) &&
                  stats.reclaimedSlabs >= 1u &&
                  stats.bytesReclaimed >= 256u * sizeof(OctreeNodePayload),
              "payload slab is reclaimed after its last entry reference drops");
        check(pool.stats().reservedBytes == controller.snapshot().allocatedBytes &&
                  pool.stats().usedBytes == controller.snapshot().usedBytes,
              "payload slab reclaim updates Task 27 accounting");
        // Remaining payloads in the live slab are untouched.
        for (int i = 256; i < 300; ++i) {
            check(payloads[static_cast<std::size_t>(i)]->brushIndex == i,
                  "surviving payload entries remain intact");
        }
        for (int i = 256; i < 300; ++i) pool.release(payloads[static_cast<std::size_t>(i)]);
        stats = pool.stats();
        check(stats.uniquePayloads == 0u && stats.liveSlots == 0u &&
                  stats.activeSlabs == 0u && stats.reservedBytes == 0u &&
                  stats.bytesReclaimed == 2u * 256u * sizeof(OctreeNodePayload),
              "all payload slabs reclaimed after final release");
        const MemoryAccountingSnapshot snapshot = controller.snapshot();
        check(snapshot.allocatedBytes == 0u && snapshot.usedBytes == 0u &&
                  snapshot.pendingAdmissionBytes == 0u &&
                  snapshot.allocationCount == snapshot.deallocationCount,
              "payload pool accounting returns to zero");
        // reset on a live pool destroys/reclaims all entries and slabs.
        OctreeNodePayload resetValue;
        resetValue.brushIndex = 99;
        pool.intern(resetValue);
        check(pool.stats().uniquePayloads == 1u, "payload interned before reset");
        pool.reset();
        stats = pool.stats();
        check(stats.uniquePayloads == 0u && stats.liveReferences == 0u &&
                  stats.reservedBytes == 0u && stats.activeSlabs == 0u &&
                  controller.snapshot().allocatedBytes == 0u,
              "payload pool reset reclaims every slab and resets live stats");
    }
    check(controller.snapshot().allocatedBytes == 0u &&
              controller.snapshot().usedBytes == 0u,
          "payload pool destruction leaves no accounted bytes");
}

void testAllocatorAccountingAndBudgetDenial() {
    TrackedObject::resetCounts();
    MemoryBudgetController controller(testConfig(4ull * 1024ull * 1024ull));
    {
        Allocator<TrackedObject> allocator(4);
        allocator.setMemoryAccount(&controller, MemoryCategory::AuthoritativeWorld,
                                   MemorySubsystem::Octree, kMemoryRegionGlobal);
        std::vector<TrackedObject*> objects;
        for (int i = 0; i < 6; ++i) objects.push_back(allocator.emplace(i));
        const std::uint64_t slabBytes = 4u * sizeof(TrackedObject);
        MemoryAccountingSnapshot snapshot = controller.snapshot();
        AllocatorStats stats = allocator.stats();
        check(snapshot.allocatedBytes == 2u * slabBytes &&
                  snapshot.reservedBytes == snapshot.allocatedBytes &&
                  snapshot.usedBytes == 6u * sizeof(TrackedObject) &&
                  stats.reservedBytes == snapshot.allocatedBytes &&
                  stats.liveBytes == snapshot.usedBytes,
              "allocator slab reservation and live bytes match Task 27");
        const std::uint64_t allocsAfterSetup = snapshot.allocationCount;
        check(allocsAfterSetup == 8u && snapshot.deallocationCount == 0u,
              "accounting counts two slab admissions and six object allocations");
        // Free two objects in slab 1 -> slab 1 empty, accounting used drops.
        allocator.deallocate(objects[4]);
        allocator.deallocate(objects[5]);
        snapshot = controller.snapshot();
        check(snapshot.usedBytes == 4u * sizeof(TrackedObject) &&
                  snapshot.deallocationCount == 2u &&
                  snapshot.allocationCount == allocsAfterSetup,
              "object deallocations reduce used bytes and counters once");
        check(allocator.reclaimEmptySlabs() == 1u,
              "empty slab reclaimed under Task 27 accounting");
        snapshot = controller.snapshot();
        stats = allocator.stats();
        check(snapshot.allocatedBytes == slabBytes &&
                  snapshot.reservedBytes == slabBytes &&
                  snapshot.usedBytes == 4u * sizeof(TrackedObject) &&
                  snapshot.deallocationCount == 3u &&
                  stats.reservedBytes == slabBytes &&
                  stats.bytesReclaimed == slabBytes,
              "slab reclaim removes full capacity and adds one deallocation");
        for (int i = 0; i < 4; ++i) allocator.deallocate(objects[static_cast<std::size_t>(i)]);
        check(allocator.reclaimEmptySlabs() == 1u,
              "last slab reclaimed");
        snapshot = controller.snapshot();
        check(snapshot.allocatedBytes == 0u && snapshot.usedBytes == 0u &&
                  snapshot.reservedBytes == 0u &&
                  snapshot.allocationCount == 8u &&
                  snapshot.deallocationCount == 8u &&
                  snapshot.pendingAdmissionBytes == 0u,
              "allocation/deallocation counters balance after full reclaim");
    }
    const MemoryAccountingSnapshot afterFirst = controller.snapshot();
    check(afterFirst.allocatedBytes == 0u && afterFirst.usedBytes == 0u &&
              afterFirst.allocationCount == afterFirst.deallocationCount,
          "controller accessor remains valid after allocator destruction");

    // Budget denial: one slab fits, second slab is refused with diagnostics.
    TrackedObject::resetCounts();
    const std::uint64_t oneSlab = 4u * sizeof(TrackedObject);
    MemoryBudgetController constrained(testConfig(oneSlab));
    Allocator<TrackedObject> allocator(4);
    allocator.setMemoryAccount(&constrained, MemoryCategory::AuthoritativeWorld,
                               MemorySubsystem::Octree, kMemoryRegionGlobal);
    std::vector<TrackedObject*> objects;
    for (int i = 0; i < 4; ++i) objects.push_back(allocator.emplace(i));
    const MemoryAccountingSnapshot beforeDenial = constrained.snapshot();
    TrackedObject* denied = allocator.emplace(99);
    AllocatorStats stats = allocator.stats();
    const MemoryAccountingSnapshot afterDenial = constrained.snapshot();
    check(denied == nullptr && stats.budgetDeniedCount == 1u &&
              stats.activeSlabs == 1u &&
              afterDenial.allocatedBytes == beforeDenial.allocatedBytes &&
              afterDenial.allocationCount == beforeDenial.allocationCount &&
              afterDenial.pendingAdmissionBytes == 0u,
          "budget denial returns null without accounting drift");
    check(constrained.admissionCount(MemoryAllocationOutcome::Failed) >= 1u,
          "budget controller records failed admission");
    for (TrackedObject* object : objects) allocator.deallocate(object);
    allocator.reclaimEmptySlabs();
    MemoryAccountingSnapshot cleared = constrained.snapshot();
    check(cleared.allocatedBytes == 0u && cleared.usedBytes == 0u &&
              cleared.allocationCount == cleared.deallocationCount &&
              cleared.pendingAdmissionBytes == 0u,
          "budget denial releases reservation and reclaim restores headroom");
    std::vector<TrackedObject*> resumed;
    for (int i = 0; i < 4; ++i) resumed.push_back(allocator.emplace(i));
    check(resumed[0] != nullptr && resumed[3] != nullptr &&
              allocator.stats().activeSlabs == 1u,
          "reclaimed budget headroom admits a new slab");
    for (TrackedObject* object : resumed) allocator.deallocate(object);
    allocator.reclaimEmptySlabs();
    check(TrackedObject::constructed.load() == TrackedObject::destroyed.load(),
          "denied allocation does not construct an object");
}

void testConcurrentAllocateDeallocateReclaim() {
    MemoryBudgetController controller(testConfig(32ull * 1024ull * 1024ull));
    std::atomic<bool> running{true};
    std::atomic<int> threadFailures{0};
    {
        OctreeAllocator allocator;
        allocator.setMemoryBudgetController(&controller);
        std::vector<std::thread> workers;
        workers.reserve(5);
        for (int t = 0; t < 4; ++t) {
            workers.emplace_back([&, t] {
                for (int round = 0; round < 50; ++round) {
                    std::vector<OctreeNode*> batch;
                    std::vector<uint> indices;
                    for (int i = 0; i < 32; ++i) {
                        OctreeNode* node = allocator.allocate();
                        if (!node) {
                            threadFailures.fetch_add(1, std::memory_order_relaxed);
                            continue;
                        }
                        node->init(Vertex(glm::vec3(0.0f), glm::vec3(0.0f),
                                          glm::vec2(0.0f), 0));
                        node->setBrush((t + i) % 4);
                        const uint index = allocator.getIndex(node);
                        if (allocator.get(index) != node) {
                            threadFailures.fetch_add(1, std::memory_order_relaxed);
                        }
                        batch.push_back(node);
                        indices.push_back(index);
                    }
                    // Validate all live indices before freeing this batch.
                    for (std::size_t i = 0; i < batch.size(); ++i) {
                        if (allocator.get(indices[i]) != batch[i]) {
                            threadFailures.fetch_add(1, std::memory_order_relaxed);
                        }
                    }
                    ChildBlock* block = allocator.childAllocator.allocate();
                    if (block) {
                        block->init();
                        const uint index = allocator.childAllocator.getIndex(block);
                        if (allocator.childAllocator.getFromIndex(index) != block)
                            threadFailures.fetch_add(1, std::memory_order_relaxed);
                        allocator.childAllocator.deallocate(block);
                    }
                    for (std::size_t i = 0; i < batch.size(); ++i) {
                        allocator.deallocate(batch[batch.size() - 1 - i]);
                    }
                }
            });
        }
        workers.emplace_back([&] {
            while (running.load(std::memory_order_relaxed)) {
                allocator.reclaimEmptySlabs();
                std::this_thread::yield();
            }
        });
        for (int t = 0; t < 4; ++t) workers[static_cast<std::size_t>(t)].join();
        running.store(false, std::memory_order_relaxed);
        workers.back().join();
        allocator.reclaimEmptySlabs();
        const OctreeMemoryStats stats = allocator.memoryStats();
        const MemoryAccountingSnapshot snapshot = controller.snapshot();
        check(threadFailures.load() == 0, "concurrent operations report no failures");
        check(stats.nodeLive == 0u && stats.childLive == 0u &&
                  stats.payloadUnique == 0u && stats.reservedBytes == 0u &&
                  stats.liveBytes == 0u && stats.activeSlabs == 0u,
              "concurrent allocate/deallocate/reclaim drains to zero");
        check(snapshot.allocatedBytes == 0u && snapshot.usedBytes == 0u &&
                  snapshot.allocationCount == snapshot.deallocationCount &&
                  snapshot.pendingAdmissionBytes == 0u,
              "concurrent accounting counters remain balanced");
    }
    check(controller.snapshot().allocatedBytes == 0u,
          "controller is clean after concurrent allocator destruction");
}

void testOctreeResetAndSerializationRegression() {
    MemoryBudgetController controller(testConfig(32ull * 1024ull * 1024ull));
    {
        Octree tree(BoundingCube(glm::vec3(-4.0f), 8.0f), 2.0f, &controller);
        const Simplifier simplifier(0.0f);
        const TriplanarMappingPainter painter;
        Octree::OctreeNodeDataHandler update = [](const OctreeNodeData&) {};
        Octree::OctreeNodeDataHandler remove = [](const OctreeNodeData&) {};
        for (int i = 0; i < 3; ++i) {
            const glm::vec3 center(static_cast<float>(i - 1) * 1.1f, 0.0f, 0.0f);
            const glm::vec3 half(0.6f);
            const Transformation model(
                BoundingBox(center - half, center + half), 0.0f, 0.0f, 0.0f);
            const BoxDistanceFunction function(model, 0.0f);
            tree.apply(AddSignedDistanceOperation(), function, SimpleBrush(i + 1),
                       painter, 0.25f, simplifier, update, remove);
        }
        const OctreeMemoryStats before = tree.memoryStats();
        check(before.nodeLive > 10u && before.reservedBytes > 0u &&
                  before.reservedBytes == controller.snapshot().allocatedBytes,
              "real octree build stays consistent with Task 27 accounting");
        // Serialize and reload the built tree.
        std::stringstream stream;
        {
            OctreeFile writer(&tree, "allocator-slab-test");
            writer.writeToStream(stream);
        }
        MemoryBudgetController loadController(testConfig(32ull * 1024ull * 1024ull));
        Octree loaded(BoundingCube(glm::vec3(-4.0f), 8.0f), 2.0f, &loadController);
        {
            OctreeFile reader(&loaded, "allocator-slab-test");
            reader.readFromStream(stream);
        }
        const float sample = tree.getSdfAt(glm::vec3(0.1f, 0.0f, 0.0f));
        const float loadedSample = loaded.getSdfAt(glm::vec3(0.1f, 0.0f, 0.0f));
        check((std::isinf(sample) && std::isinf(loadedSample)) ||
                  sample == loadedSample,
              "octree serialization round-trips after allocator lifetime changes");
        // Reset destroys every live object/slab and reallocates only a root.
        tree.reset();
        const OctreeMemoryStats afterReset = tree.memoryStats();
        check(afterReset.nodeLive == 1u && afterReset.nodeBlocks == 1u &&
                  afterReset.childLive == 0u && afterReset.childBlocks == 0u &&
                  afterReset.payloadUnique == 1u &&
                  afterReset.payloadLiveReferences == 1u &&
                  afterReset.reservedBytes > 0u &&
                  controller.snapshot().allocatedBytes == afterReset.reservedBytes,
              "octree reset reclaims old slabs and keeps exact accounting");
        check(tree.reclaimEmptySlabs() == 0u,
              "no empty slabs remain after octree reset");
    }
    const MemoryAccountingSnapshot finalSnapshot = controller.snapshot();
    check(finalSnapshot.allocatedBytes == 0u &&
              finalSnapshot.usedBytes == 0u &&
              finalSnapshot.allocationCount == finalSnapshot.deallocationCount,
          "octree destruction releases every accounted byte");
}

} // namespace

int main() {
    testAllocatorStableSlabsAndReuse();
    testAllocatorResetAndDestructionLifetime();
    testOctreeAllocatorNodeAndChildReclamation();
    testOctreeNodeChildLinksAndStaleIndices();
    testPayloadPoolSharingRefCountAndReclaim();
    testAllocatorAccountingAndBudgetDenial();
    testConcurrentAllocateDeallocateReclaim();
    testOctreeResetAndSerializationRegression();
    std::printf("allocator_slab_reclamation_test: %d checks, %d failures\n",
                checks, failures);
    return failures == 0 ? 0 : 1;
}
