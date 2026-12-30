#pragma once

#include <cstdint>
#include <limits>
#include <memory>
#include <vector>

#include "src/geometry/octree/residency/ChunkKey.hpp"
#include "src/geometry/octree/residency/ChunkLedgerState.hpp"
#include "src/geometry/octree/residency/ChunkLoadCompletion.hpp"
#include "src/geometry/octree/residency/ChunkPagerConfig.hpp"
#include "src/geometry/octree/residency/ChunkPagerDiagnostics.hpp"
#include "src/geometry/octree/residency/ChunkPriority.hpp"
#include "src/geometry/octree/residency/ChunkResult.hpp"
#include "src/geometry/octree/residency/ChunkSaveCompletion.hpp"
#include "src/geometry/octree/residency/ChunkSource.hpp"
#include "src/geometry/octree/residency/ChunkStore.hpp"

// Bounded parallel chunk persistence pager (CPU only, Vulkan-free).
//
// Safe save workers and bounded safe load workers process one independent
// chunk end-to-end: snapshot capture under Octree::treeMutex shared lock with
// immediate lock release, validation, serialization/streaming gzip, unique
// temp file+fsync+atomic rename+directory fsync; load workers read/validate the
// fixed header before allocating payload memory, bounded decompress/validate
// and return an immutable detached ChunkSnapshot. Queues hold lightweight
// descriptors only and coalesce duplicate saves/loads per ChunkKey.
//
// This phase implements storage/pager only: it does not integrate live
// page-out/page-in, eviction, allocator slab reclamation, GPU destruction or
// renderer changes.
class ChunkPager {
public:
    explicit ChunkPager(std::shared_ptr<ChunkStore> store,
                        const ChunkPagerConfig& config = {});
    ~ChunkPager();
    ChunkPager(const ChunkPager&) = delete;
    ChunkPager& operator=(const ChunkPager&) = delete;

    // Validates configuration and starts the bounded save/load worker pools.
    ChunkResult init();

    // Registers the source for one chunk key. The key and cube bounds must
    // match the store manifest lattice.
    ChunkResult registerSource(const ChunkSource& source);

    // Explicit mutation-revision API. Increments currentRevision, marks the
    // chunk dirty and preserves any in-flight save at its older captured
    // revision. This pager does not claim automatic edit tracking; callers
    // connect scene mutation paths to markDirty().
    ChunkResult markDirty(const ChunkKey& key, std::uint64_t* outRevision = nullptr);

    ChunkResult requestSave(const ChunkKey& key,
                            ChunkPriority priority = ChunkPriority::Normal,
                            std::uint64_t* outRequestId = nullptr);
    ChunkResult requestLoad(const ChunkKey& key,
                            ChunkPriority priority = ChunkPriority::Normal,
                            std::uint64_t* outRequestId = nullptr);

    // Cancels a queued request (removes descriptor when it is the last waiter)
    // or flags an active job to abort at its next phase boundary before
    // publication/integration. Returns InvalidArgument for unknown/completed
    // tickets.
    ChunkResult cancelRequest(std::uint64_t requestId);

    ChunkResult queryLedger(const ChunkKey& key, ChunkLedgerState& out) const;
    std::uint64_t persistedRevision(const ChunkKey& key) const;
    std::uint64_t currentRevision(const ChunkKey& key) const;

    std::vector<ChunkSaveCompletion> pollSaveCompletions(
        std::size_t maxCount = std::numeric_limits<std::size_t>::max());
    std::vector<ChunkLoadCompletion> pollLoadCompletions(
        std::size_t maxCount = std::numeric_limits<std::size_t>::max());

    ChunkPagerDiagnostics diagnostics() const;

    // Stops accepting work, cancels queued requests, flags active jobs to abort
    // at phase boundaries without publishing partial data, discards undrained
    // completions, joins all workers and releases retained source pointers and
    // scratch reservations. Idempotent. Pending completions are not delivered
    // after stop().
    void stop();
    bool running() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
