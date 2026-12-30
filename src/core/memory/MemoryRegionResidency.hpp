#pragma once

#include <cstdint>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "src/core/memory/MemoryCategory.hpp"
#include "src/core/memory/MemoryRegionId.hpp"
#include "src/core/memory/MemorySubsystem.hpp"

// Region residency bookkeeping used by streaming/geology caches. Tracks
// region identity, bytes, ownership category, pin/active-user counts, last-use
// tick and camera distance. Eviction selection never picks authoritative,
// unsaved, pinned, active or in-flight regions; among eligible regions it
// prefers lowest reuse/priority and greatest distance, with regeneration cost
// as a tie-breaker.
class MemoryRegionResidency {
public:
    enum class RegionState : std::uint8_t {
        Unloaded = 0,
        Loading,
        Resident,
        Evicted,
        Failed
    };

    struct RegionRecord {
        MemoryRegionId id = kMemoryRegionGlobal;
        MemorySubsystem subsystem = MemorySubsystem::Other;
        MemoryCategory category = MemoryCategory::ReconstructibleDerived;
        RegionState state = RegionState::Unloaded;
        std::uint64_t bytes = 0;
        std::uint64_t generation = 0;
        std::uint64_t lastUseTick = 0;
        std::uint32_t pinCount = 0;
        std::uint32_t activeUsers = 0;
        float priority = 0.0f;
        float cameraDistance = 0.0f;
        float regenerationCost = 1.0f;
        bool authoritative = false;
        bool unsavedChanges = false;
        bool inFlight = false;
        float minX = 0.0f;
        float minZ = 0.0f;
        float maxX = 0.0f;
        float maxZ = 0.0f;

        // Persistence-aware residency metadata (Phase 4). These fields mirror
        // the chunk manager ledger; generic eviction still rejects authoritative
        // records and never uses paging flags to page data out.
        bool persisted = false;
        bool durableCurrent = false;
        bool pagingOut = false;
        bool pagingIn = false;
        std::uint64_t currentRevision = 0;
        std::uint64_t persistedRevision = 0;
        std::uint64_t persistedFileBytes = 0;
        std::uint32_t persistedFileCrc32 = 0;
        std::uint8_t durability = 0;
    };
    struct EvictionCandidate {
        MemoryRegionId id = kMemoryRegionGlobal;
        std::uint64_t bytes = 0;
        bool eligible = false;
    };

    // Registers or replaces a region descriptor. Existing runtime fields
    // (state/generation/lastUse) are preserved on update when keepRuntime is
    // true.
    void registerRegion(const RegionRecord& record, bool keepRuntime = true);
    bool eraseRegion(MemoryRegionId id);
    void clear();

    bool setState(MemoryRegionId id, RegionState state);
    bool setInFlight(MemoryRegionId id, bool inFlight);
    bool setAuthoritative(MemoryRegionId id, bool authoritative);
    bool setUnsavedChanges(MemoryRegionId id, bool unsavedChanges);
    bool setBytes(MemoryRegionId id, std::uint64_t bytes);
    bool touch(MemoryRegionId id, float cameraDistance = -1.0f);
    bool pin(MemoryRegionId id);
    bool unpin(MemoryRegionId id);
    bool acquireUser(MemoryRegionId id);
    bool releaseUser(MemoryRegionId id);
    bool recordLoaded(MemoryRegionId id, std::uint64_t bytes);

    // Explicit pager-owned persistence transitions. beginPageOut/beginPageIn
    // mark in-flight protection without changing retained bytes; complete
    // transitions update state/bytes/generation only after the real operation.
    bool beginPageOut(MemoryRegionId id);
    bool completePageOut(MemoryRegionId id);
    bool abortPageOut(MemoryRegionId id);
    bool beginPageIn(MemoryRegionId id);
    bool completePageIn(MemoryRegionId id, std::uint64_t bytes);
    bool abortPageIn(MemoryRegionId id, bool failed = false);
    bool setPersistence(MemoryRegionId id, std::uint64_t currentRevision,
                        std::uint64_t persistedRevision, bool persisted,
                        bool durableCurrent, std::uint64_t fileBytes,
                        std::uint32_t fileCrc32, std::uint8_t durability);

    bool find(MemoryRegionId id, RegionRecord& out) const;
    std::vector<RegionRecord> records() const;
    std::uint64_t totalBytes() const;
    // Picks up to `maxCount` safe eviction candidates for the requested
    // subsystem (Other means any) whose bytes fit `targetBytes` (0 = no byte
    // cap, at least one candidate when eligible and maxCount > 0).
    std::vector<EvictionCandidate> selectEvictionCandidates(
        std::uint64_t targetBytes, MemorySubsystem subsystem,
        std::size_t maxCount) const;
    // Marks selected regions Evicted and clears their bytes/residency while
    // preserving the descriptor and incrementing generation for stable reload.
    std::uint64_t evictSafe(std::uint64_t targetBytes,
                            MemorySubsystem subsystem,
                            std::size_t maxCount,
                            std::size_t* outCount = nullptr);
    static bool isEvictable(const RegionRecord& record);

private:
    mutable std::mutex mutex_;
    std::unordered_map<MemoryRegionId, RegionRecord> regions_;
    std::uint64_t tick_ = 0;
    std::uint64_t nextGeneration_ = 1;
};
