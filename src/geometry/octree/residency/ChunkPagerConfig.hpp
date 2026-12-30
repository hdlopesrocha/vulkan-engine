#pragma once

#include <cstdint>

#include "src/geometry/octree/residency/ChunkCodecOptions.hpp"
#include "src/geometry/octree/residency/ChunkError.hpp"

// Bounded save/load pager configuration. Both directions have independent
// worker pools, descriptor queues, transient byte budgets and completion
// handoff limits. Worker pools are one job per chunk end-to-end (no split CPU/IO
// stages) for this phase. Byte reservations are fixed per active job so large
// snapshot/compression/decompression buffers are reserved before allocation;
// budget unavailability leaves requests queued (deferred) behind bounded queue
// capacity.
struct ChunkPagerConfig {
    std::uint32_t saveWorkers = 2;
    std::uint32_t loadWorkers = 2;
    std::uint32_t maxQueuedSaveRequests = 32;
    std::uint32_t maxQueuedLoadRequests = 32;
    std::uint32_t maxCompletedSaveNotices = 64;
    std::uint32_t maxCompletedLoadNotices = 16;
    std::uint64_t maxSaveScratchBytes = 128ull << 20;
    std::uint64_t maxLoadScratchBytes = 128ull << 20;
    std::uint32_t maxOpenFiles = 8;
    bool syncFile = true;
    bool syncDirectory = true;
    ChunkCodecOptions codec;

    // Conservative per-job reservations charged to the transient budgets
    // before snapshot/payload/compression allocations occur.
    std::uint64_t saveJobReservationBytes() const;
    std::uint64_t loadJobReservationBytes() const;

    ChunkError validate() const;
};
