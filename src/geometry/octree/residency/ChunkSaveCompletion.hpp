#pragma once

#include <cstdint>
#include <vector>

#include "src/geometry/octree/residency/ChunkError.hpp"
#include "src/geometry/octree/residency/ChunkKey.hpp"
#include "src/geometry/octree/residency/ChunkPayloadKind.hpp"

// Completion notice for one coalesced save job. requestIds lists every save
// ticket that joined the same underlying job. `stale` means the job published
// its captured revision while a newer local revision remained dirty, so the
// ledger did not mark the chunk clean.
struct ChunkSaveCompletion {
    ChunkKey key;
    std::uint64_t revision = 0;
    std::uint64_t persistedRevision = 0;
    bool success = false;
    bool published = false;
    bool cancelled = false;
    bool stale = false;
    ChunkPayloadKind kind = ChunkPayloadKind::OctreeGzip;
    std::uint64_t fileBytes = 0;
    std::uint32_t payloadCrc32 = 0;
    std::vector<std::uint64_t> requestIds;
    ChunkError error;
};
