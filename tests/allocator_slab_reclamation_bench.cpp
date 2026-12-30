// Reproducible CPU-only benchmark for stable slab reclamation. Compares the
// previous no-reclamation retention behavior (free objects without calling
// reclaim) with explicit reclamation, recording allocator accounting, process
// RSS separately, and operation timings. No Vulkan/GPU dependency.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#if defined(__unix__) || defined(__APPLE__)
#include <unistd.h>
#endif

#include <glm/glm.hpp>

#include "src/core/math/geometry/Vertex.hpp"
#include "src/core/memory/MemoryBudgetController.hpp"
#include "src/geometry/octree/Allocator.hpp"
#include "src/geometry/octree/OctreeAllocator.hpp"
#include "src/geometry/octree/OctreeNode.hpp"
#include "src/geometry/octree/OctreeNodePayload.hpp"
#include "src/geometry/octree/OctreeNodePayloadPool.hpp"

namespace {

using Clock = std::chrono::steady_clock;

double ms(Clock::time_point start, Clock::time_point end) {
    return std::chrono::duration<double, std::milli>(end - start).count();
}

std::int64_t readRssBytes() {
#if defined(__unix__) || defined(__APPLE__)
    std::ifstream in("/proc/self/statm");
    long totalPages = 0;
    long residentPages = 0;
    if (in >> totalPages >> residentPages) {
        (void)totalPages;
        long pageSize = ::sysconf(_SC_PAGESIZE);
        if (pageSize <= 0) pageSize = 4096;
        return static_cast<std::int64_t>(residentPages) *
               static_cast<std::int64_t>(pageSize);
    }
#else
    (void)0;
#endif
    return -1;
}

struct BenchObject {
    std::uint64_t words[4];
    explicit BenchObject(std::uint64_t seed = 0) {
        words[0] = seed;
        words[1] = seed ^ 0x9e3779b97f4a7c15ull;
        words[2] = seed * 6364136223846793005ull + 1442695040888963407ull;
        words[3] = words[1] + words[2];
    }
};

struct SlabScenarioResult {
    double allocateMs = 0.0;
    double freeMs = 0.0;
    double reclaimMs = 0.0;
    std::uint64_t allocateOperations = 0;
    std::uint64_t freeOperations = 0;
    std::uint64_t groups = 0;
    std::uint64_t allocatedGroups = 0;
    std::uint64_t freedGroups = 0;
    std::uint64_t survivingGroups = 0;
    std::uint64_t slabsReclaimed = 0;
    std::uint64_t reservedBeforeReclaim = 0;
    std::uint64_t reservedAfterReclaim = 0;
    std::uint64_t liveBytes = 0;
    std::uint64_t bytesReclaimed = 0;
    std::uint64_t staleIndicesRejected = 0;
    std::uint64_t survivingChecksPassed = 0;
    std::uint64_t survivingChecksFailed = 0;
    std::int64_t rssAfterFreeBytes = -1;
    std::int64_t rssAfterReclaimBytes = -1;
    std::int64_t rssAfterDestroyBytes = -1;
};

// Every group is exactly one slab (1024 slots). Freeing groups therefore
// releases whole slabs; keeping every fourth group leaves live survivors in
// stable slots across the released holes.
SlabScenarioResult runSlabScenario(bool reclaim, int groupCount,
                                   int slotsPerGroup) {
    SlabScenarioResult result;
    result.groups = static_cast<std::uint64_t>(groupCount);
    const auto startAlloc = Clock::now();
    std::vector<std::vector<BenchObject*>> groups;
    std::uint32_t staleIndex = 0;
    bool hasStaleIndex = false;
    {
        Allocator<BenchObject> allocator(1024);
        groups.resize(static_cast<std::size_t>(groupCount));
        for (int g = 0; g < groupCount; ++g) {
            auto& group = groups[static_cast<std::size_t>(g)];
            group.reserve(static_cast<std::size_t>(slotsPerGroup));
            for (int i = 0; i < slotsPerGroup; ++i) {
                const std::uint64_t seed =
                    static_cast<std::uint64_t>(g * slotsPerGroup + i);
                BenchObject* object = allocator.emplace(seed);
                if (!object) continue;
                group.push_back(object);
                if (g == 1 && i == 0) {
                    staleIndex = allocator.getIndex(object);
                    hasStaleIndex = true;
                }
            }
        }
        result.allocatedGroups = static_cast<std::uint64_t>(groupCount);
        result.allocateOperations = static_cast<std::uint64_t>(
            groupCount * slotsPerGroup);
        const auto endAlloc = Clock::now();
        result.allocateMs = ms(startAlloc, endAlloc);

        // Free every group whose index is not divisible by four. Keep group 0
        // and the other surviving groups live for post-reclaim validation.
        const auto startFree = Clock::now();
        std::uint64_t freed = 0;
        for (int g = 0; g < groupCount; ++g) {
            if (g % 4 == 0) continue;
            auto& group = groups[static_cast<std::size_t>(g)];
            for (BenchObject* object : group) allocator.deallocate(object);
            std::vector<BenchObject*>().swap(group);
            ++freed;
        }
        result.freedGroups = freed;
        result.freeOperations = freed * static_cast<std::uint64_t>(slotsPerGroup);
        const auto endFree = Clock::now();
        result.freeMs = ms(startFree, endFree);
        result.reservedBeforeReclaim = allocator.stats().reservedBytes;
        result.rssAfterFreeBytes = readRssBytes();
        if (reclaim) {
            const auto startReclaim = Clock::now();
            result.slabsReclaimed =
                static_cast<std::uint64_t>(allocator.reclaimEmptySlabs());
            const auto endReclaim = Clock::now();
            result.reclaimMs = ms(startReclaim, endReclaim);
        }
        const AllocatorStats after = allocator.stats();
        result.reservedAfterReclaim = after.reservedBytes;
        result.liveBytes = after.liveBytes;
        result.bytesReclaimed = after.bytesReclaimed;
        result.rssAfterReclaimBytes = readRssBytes();

        std::uint64_t survivors = 0;
        for (int g = 0; g < groupCount; ++g) {
            if (g % 4 != 0) continue;
            auto& group = groups[static_cast<std::size_t>(g)];
            if (!group.empty()) ++survivors;
            for (std::size_t i = 0; i < group.size(); ++i) {
                const std::uint64_t seed =
                    static_cast<std::uint64_t>(g * slotsPerGroup +
                                               static_cast<int>(i));
                BenchObject* object = group[i];
                const uint index = allocator.getIndex(object);
                const bool valid =
                    object->words[0] == seed &&
                    allocator.getFromIndex(index) == object &&
                    index / 1024u < after.tableSlots;
                if (valid)
                    ++result.survivingChecksPassed;
                else
                    ++result.survivingChecksFailed;
            }
        }
        result.survivingGroups = survivors;
        if (hasStaleIndex) {
            try {
                (void)allocator.getFromIndex(staleIndex);
            } catch (const std::runtime_error&) {
                ++result.staleIndicesRejected;
            }
        }
        groups.clear();
        // Scope destruction frees all remaining live slabs; measured RSS below
        // is taken after the allocator has been destroyed.
        result.rssAfterDestroyBytes = readRssBytes();
    }
    result.rssAfterDestroyBytes = readRssBytes();
    return result;
}

struct PoolScenarioResult {
    double internMs = 0.0;
    double releaseMs = 0.0;
    std::uint64_t uniqueBefore = 0;
    std::uint64_t uniqueAfter = 0;
    std::uint64_t reservedBefore = 0;
    std::uint64_t reservedAfter = 0;
    std::uint64_t reclaimedSlabs = 0;
    std::uint64_t bytesReclaimed = 0;
    std::uint64_t survivingChecks = 0;
};

PoolScenarioResult runPayloadPoolScenario() {
    PoolScenarioResult result;
    OctreeNodePayloadPool pool;
    std::vector<const OctreeNodePayload*> entries;
    const int count = 2048; // 8 payload slabs of 256 slots
    entries.reserve(static_cast<std::size_t>(count));
    const auto internStart = Clock::now();
    for (int i = 0; i < count; ++i) {
        OctreeNodePayload value;
        value.brushIndex = i;
        value.textureType = i % 7;
        value.data = glm::vec2(static_cast<float>(i) * 0.001f, 0.25f);
        for (int j = 0; j < 8; ++j)
            value.sdf[j] =
                static_cast<float>(i) * 0.01f + static_cast<float>(j);
        entries.push_back(pool.intern(value));
    }
    const auto internEnd = Clock::now();
    result.internMs = ms(internStart, internEnd);
    OctreeNodePayloadPoolStats before = pool.stats();
    result.uniqueBefore = before.uniquePayloads;
    result.reservedBefore = before.reservedBytes;
    // Release 1536 entries (6 slabs); keep the remaining 512 (2 slabs).
    const auto releaseStart = Clock::now();
    for (int i = 0; i < count * 3 / 4; ++i) {
        pool.release(entries[static_cast<std::size_t>(i)]);
    }
    const auto releaseEnd = Clock::now();
    result.releaseMs = ms(releaseStart, releaseEnd);
    OctreeNodePayloadPoolStats after = pool.stats();
    result.uniqueAfter = after.uniquePayloads;
    result.reservedAfter = after.reservedBytes;
    result.reclaimedSlabs = after.reclaimedSlabs;
    result.bytesReclaimed = after.bytesReclaimed;
    for (int i = count * 3 / 4; i < count; ++i) {
        const OctreeNodePayload* entry = entries[static_cast<std::size_t>(i)];
        if (entry->brushIndex == i) ++result.survivingChecks;
    }
    for (int i = count * 3 / 4; i < count; ++i) {
        pool.release(entries[static_cast<std::size_t>(i)]);
    }
    return result;
}

struct OctreeAllocatorScenarioResult {
    double allocateMs = 0.0;
    double redeemMs = 0.0;
    std::uint64_t reservedBefore = 0;
    std::uint64_t reservedAfter = 0;
    std::uint64_t nodeLiveAfter = 0;
    std::uint64_t childLiveAfter = 0;
    std::uint64_t nodeSlabsBefore = 0;
    std::uint64_t nodeSlabsAfter = 0;
    std::uint64_t payloadSlabsAfter = 0;
    std::uint64_t reclaimedSlabs = 0;
    std::uint64_t survivingValid = 0;
    std::uint64_t survivingInvalid = 0;
};

OctreeAllocatorScenarioResult runOctreeAllocatorScenario() {
    OctreeAllocatorScenarioResult result;
    OctreeAllocator allocator;
    const int groups = 8;
    const int nodesPerGroup = 1024;
    std::vector<OctreeNode*> nodes;
    std::vector<ChildBlock*> blocks;
    nodes.reserve(static_cast<std::size_t>(groups * nodesPerGroup));
    blocks.reserve(static_cast<std::size_t>(groups * nodesPerGroup));
    std::vector<std::uint64_t> nodeValues;
    nodeValues.reserve(static_cast<std::size_t>(groups * nodesPerGroup));
    const auto allocateStart = Clock::now();
    for (int g = 0; g < groups; ++g) {
        for (int i = 0; i < nodesPerGroup; ++i) {
            OctreeNode* node = allocator.allocate();
            if (!node) continue;
            node->init(Vertex(glm::vec3(0.0f), glm::vec3(0.0f),
                              glm::vec2(0.0f), 0));
            node->setBrush((g % 4) * 7 + (i % 5));
            nodes.push_back(node);
            nodeValues.push_back(
                static_cast<std::uint64_t>(g * nodesPerGroup + i));
        }
        for (int i = 0; i < nodesPerGroup; ++i) {
            ChildBlock* block = allocator.childAllocator.allocate();
            if (!block) continue;
            block->init();
            blocks.push_back(block);
        }
    }
    const auto allocateEnd = Clock::now();
    result.allocateMs = ms(allocateStart, allocateEnd);
    OctreeMemoryStats before = allocator.memoryStats();
    result.reservedBefore = before.reservedBytes;
    result.nodeSlabsBefore = before.nodeBlocks;
    const auto redeemStart = Clock::now();
    for (int g = 1; g < groups; g += 2) {
        const std::size_t begin = static_cast<std::size_t>(g * nodesPerGroup);
        for (int i = 0; i < nodesPerGroup; ++i) {
            const std::size_t idx = begin + static_cast<std::size_t>(i);
            if (idx < nodes.size()) allocator.deallocate(nodes[idx]);
            if (idx < blocks.size())
                allocator.childAllocator.deallocate(blocks[idx]);
        }
    }
    result.reclaimedSlabs =
        static_cast<std::uint64_t>(allocator.reclaimEmptySlabs());
    const auto redeemEnd = Clock::now();
    result.redeemMs = ms(redeemStart, redeemEnd);
    OctreeMemoryStats after = allocator.memoryStats();
    result.reservedAfter = after.reservedBytes;
    result.nodeLiveAfter = after.nodeLive;
    result.childLiveAfter = after.childLive;
    result.nodeSlabsAfter = after.nodeBlocks;
    result.payloadSlabsAfter = after.payloadActiveSlabs;
    // Validate surviving groups (even group indices).
    for (int g = 0; g < groups; g += 2) {
        for (int i = 0; i < nodesPerGroup; ++i) {
            const std::size_t idx = static_cast<std::size_t>(g * nodesPerGroup + i);
            if (idx >= nodes.size()) continue;
            OctreeNode* node = nodes[idx];
            try {
                const uint index = allocator.getIndex(node);
                const bool valid =
                    allocator.get(index) == node &&
                    node->getBrush() == ((g % 4) * 7 + (i % 5)) &&
                    nodeValues[idx] ==
                        static_cast<std::uint64_t>(g * nodesPerGroup + i);
                if (valid) ++result.survivingValid;
                else ++result.survivingInvalid;
            } catch (const std::exception&) {
                ++result.survivingInvalid;
            }
        }
    }
    // Free the remaining even groups; odd groups were already freed.
    for (int g = 0; g < groups; g += 2) {
        for (int i = 0; i < nodesPerGroup; ++i) {
            const std::size_t idx = static_cast<std::size_t>(g * nodesPerGroup + i);
            if (idx < nodes.size()) allocator.deallocate(nodes[idx]);
            if (idx < blocks.size())
                allocator.childAllocator.deallocate(blocks[idx]);
        }
    }
    allocator.reclaimEmptySlabs();
    return result;
}

} // namespace

int main(int argc, char** argv) {
    const std::string outputDir = argc > 1 ? argv[1] : ".";
    const int groupCount = 512;
    const int slotsPerGroup = 1024;

    const std::int64_t rssStart = readRssBytes();
    const SlabScenarioResult noReclaim =
        runSlabScenario(false, groupCount, slotsPerGroup);
    const std::int64_t rssBetween = readRssBytes();
    const SlabScenarioResult reclaim =
        runSlabScenario(true, groupCount, slotsPerGroup);
    const std::int64_t rssEnd = readRssBytes();
    const PoolScenarioResult pool = runPayloadPoolScenario();
    const OctreeAllocatorScenarioResult octree = runOctreeAllocatorScenario();

    std::printf("allocator slab reclamation benchmark\n");
    std::printf("config groups=%d slots_per_group=%d slab_bytes=%zu\n",
                groupCount, slotsPerGroup,
                static_cast<std::size_t>(slotsPerGroup * sizeof(BenchObject)));
    std::printf("no_reclaim allocate_ms=%.3f free_ms=%.3f reserved_before=%llu "
                "reserved_after=%llu live_bytes=%llu rss_after_free=%lld "
                "rss_after_destroy=%lld survivors=%llu failures=%llu\n",
                noReclaim.allocateMs, noReclaim.freeMs,
                static_cast<unsigned long long>(noReclaim.reservedAfterReclaim),
                static_cast<unsigned long long>(noReclaim.reservedAfterReclaim),
                static_cast<unsigned long long>(noReclaim.liveBytes),
                static_cast<long long>(noReclaim.rssAfterReclaimBytes),
                static_cast<long long>(noReclaim.rssAfterDestroyBytes),
                static_cast<unsigned long long>(
                    noReclaim.survivingChecksPassed),
                static_cast<unsigned long long>(
                    noReclaim.survivingChecksFailed));
    std::printf("reclaim allocate_ms=%.3f free_ms=%.3f reclaim_ms=%.3f "
                "reserved_before=%llu reserved_after=%llu live_bytes=%llu "
                "bytes_reclaimed=%llu slabs_reclaimed=%llu "
                "rss_after_free=%lld rss_after_reclaim=%lld "
                "rss_after_destroy=%lld survivors=%llu failures=%llu "
                "stale_rejected=%llu\n",
                reclaim.allocateMs, reclaim.freeMs, reclaim.reclaimMs,
                static_cast<unsigned long long>(reclaim.reservedBeforeReclaim),
                static_cast<unsigned long long>(reclaim.reservedAfterReclaim),
                static_cast<unsigned long long>(reclaim.liveBytes),
                static_cast<unsigned long long>(reclaim.bytesReclaimed),
                static_cast<unsigned long long>(reclaim.slabsReclaimed),
                static_cast<long long>(reclaim.rssAfterFreeBytes),
                static_cast<long long>(reclaim.rssAfterReclaimBytes),
                static_cast<long long>(reclaim.rssAfterDestroyBytes),
                static_cast<unsigned long long>(
                    reclaim.survivingChecksPassed),
                static_cast<unsigned long long>(
                    reclaim.survivingChecksFailed),
                static_cast<unsigned long long>(reclaim.staleIndicesRejected));
    std::printf("payload_pool intern_ms=%.3f release_ms=%.3f unique_before=%llu "
                "unique_after=%llu reserved_before=%llu reserved_after=%llu "
                "reclaimed_slabs=%llu bytes_reclaimed=%llu survivors=%llu\n",
                pool.internMs, pool.releaseMs,
                static_cast<unsigned long long>(pool.uniqueBefore),
                static_cast<unsigned long long>(pool.uniqueAfter),
                static_cast<unsigned long long>(pool.reservedBefore),
                static_cast<unsigned long long>(pool.reservedAfter),
                static_cast<unsigned long long>(pool.reclaimedSlabs),
                static_cast<unsigned long long>(pool.bytesReclaimed),
                static_cast<unsigned long long>(pool.survivingChecks));
    std::printf("octree_allocator allocate_ms=%.3f redeem_ms=%.3f "
                "reserved_before=%llu reserved_after=%llu "
                "node_live_after=%llu child_live_after=%llu "
                "node_slabs_before=%llu node_slabs_after=%llu "
                "payload_slabs_after=%llu reclaimed_slabs=%llu "
                "survivors_valid=%llu survivors_invalid=%llu\n",
                octree.allocateMs, octree.redeemMs,
                static_cast<unsigned long long>(octree.reservedBefore),
                static_cast<unsigned long long>(octree.reservedAfter),
                static_cast<unsigned long long>(octree.nodeLiveAfter),
                static_cast<unsigned long long>(octree.childLiveAfter),
                static_cast<unsigned long long>(octree.nodeSlabsBefore),
                static_cast<unsigned long long>(octree.nodeSlabsAfter),
                static_cast<unsigned long long>(octree.payloadSlabsAfter),
                static_cast<unsigned long long>(octree.reclaimedSlabs),
                static_cast<unsigned long long>(octree.survivingValid),
                static_cast<unsigned long long>(octree.survivingInvalid));
    std::printf("rss_start=%lld rss_between_runs=%lld rss_end=%lld\n",
                static_cast<long long>(rssStart),
                static_cast<long long>(rssBetween),
                static_cast<long long>(rssEnd));

    std::ofstream json(outputDir + "/benchmark_raw.json");
    json << "{\n";
    json << "  \"config\": {\"groups\": " << groupCount
         << ", \"slots_per_group\": " << slotsPerGroup
         << ", \"slab_bytes\": " << (slotsPerGroup * sizeof(BenchObject))
         << ", \"slots_per_slab\": 1024},\n";
    json << "  \"rss\": {\"start\": " << rssStart
         << ", \"between_runs\": " << rssBetween << ", \"end\": " << rssEnd
         << "},\n";
    auto writeSlab = [&](const char* name, const SlabScenarioResult& r,
                         bool last) {
        json << "  \"" << name << "\": {\n";
        json << "    \"allocate_ms\": " << r.allocateMs << ",\n";
        json << "    \"free_ms\": " << r.freeMs << ",\n";
        json << "    \"reclaim_ms\": " << r.reclaimMs << ",\n";
        json << "    \"allocate_ops\": " << r.allocateOperations << ",\n";
        json << "    \"free_ops\": " << r.freeOperations << ",\n";
        json << "    \"allocate_ns_per_op\": "
             << (r.allocateOperations > 0
                     ? r.allocateMs * 1.0e6 /
                           static_cast<double>(r.allocateOperations)
                     : 0.0)
             << ",\n";
        json << "    \"free_ns_per_op\": "
             << (r.freeOperations > 0
                     ? r.freeMs * 1.0e6 /
                           static_cast<double>(r.freeOperations)
                     : 0.0)
             << ",\n";
        json << "    \"reclaim_ns_per_slab\": "
             << (r.slabsReclaimed > 0
                     ? r.reclaimMs * 1.0e6 /
                           static_cast<double>(r.slabsReclaimed)
                     : 0.0)
             << ",\n";
        json << "    \"groups\": " << r.groups << ",\n";
        json << "    \"freed_groups\": " << r.freedGroups << ",\n";
        json << "    \"surviving_groups\": " << r.survivingGroups << ",\n";
        json << "    \"slabs_reclaimed\": " << r.slabsReclaimed << ",\n";
        json << "    \"reserved_before_reclaim\": " << r.reservedBeforeReclaim
             << ",\n";
        json << "    \"reserved_after_reclaim\": " << r.reservedAfterReclaim
             << ",\n";
        json << "    \"live_bytes\": " << r.liveBytes << ",\n";
        json << "    \"bytes_reclaimed\": " << r.bytesReclaimed << ",\n";
        json << "    \"stale_indices_rejected\": " << r.staleIndicesRejected
             << ",\n";
        json << "    \"surviving_checks_passed\": "
             << r.survivingChecksPassed << ",\n";
        json << "    \"surviving_checks_failed\": "
             << r.survivingChecksFailed << ",\n";
        json << "    \"rss_after_free\": " << r.rssAfterFreeBytes << ",\n";
        json << "    \"rss_after_reclaim\": " << r.rssAfterReclaimBytes << ",\n";
        json << "    \"rss_after_destroy\": " << r.rssAfterDestroyBytes << "\n";
        json << "  }" << (last ? "\n" : ",\n");
    };
    writeSlab("no_reclamation", noReclaim, false);
    writeSlab("reclamation", reclaim, false);
    json << "  \"payload_pool\": {\n";
    json << "    \"intern_ms\": " << pool.internMs << ",\n";
    json << "    \"release_ms\": " << pool.releaseMs << ",\n";
    json << "    \"unique_before\": " << pool.uniqueBefore << ",\n";
    json << "    \"unique_after\": " << pool.uniqueAfter << ",\n";
    json << "    \"reserved_before\": " << pool.reservedBefore << ",\n";
    json << "    \"reserved_after\": " << pool.reservedAfter << ",\n";
    json << "    \"reclaimed_slabs\": " << pool.reclaimedSlabs << ",\n";
    json << "    \"bytes_reclaimed\": " << pool.bytesReclaimed << ",\n";
    json << "    \"surviving_checks\": " << pool.survivingChecks << "\n";
    json << "  },\n";
    json << "  \"octree_allocator\": {\n";
    json << "    \"allocate_ms\": " << octree.allocateMs << ",\n";
    json << "    \"redeem_ms\": " << octree.redeemMs << ",\n";
    json << "    \"reserved_before\": " << octree.reservedBefore << ",\n";
    json << "    \"reserved_after\": " << octree.reservedAfter << ",\n";
    json << "    \"node_live_after\": " << octree.nodeLiveAfter << ",\n";
    json << "    \"child_live_after\": " << octree.childLiveAfter << ",\n";
    json << "    \"node_slabs_before\": " << octree.nodeSlabsBefore << ",\n";
    json << "    \"node_slabs_after\": " << octree.nodeSlabsAfter << ",\n";
    json << "    \"payload_slabs_after\": " << octree.payloadSlabsAfter << ",\n";
    json << "    \"reclaimed_slabs\": " << octree.reclaimedSlabs << ",\n";
    json << "    \"survivors_valid\": " << octree.survivingValid << ",\n";
    json << "    \"survivors_invalid\": " << octree.survivingInvalid << "\n";
    json << "  }\n";
    json << "}\n";
    return (noReclaim.survivingChecksFailed == 0 &&
            reclaim.survivingChecksFailed == 0 &&
            reclaim.staleIndicesRejected == 1 &&
            reclaim.survivingChecksPassed > 0 &&
            pool.survivingChecks == 512 &&
            octree.survivingInvalid == 0 &&
            octree.survivingValid > 0)
               ? 0
               : 1;
}
