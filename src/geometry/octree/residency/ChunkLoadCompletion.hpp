#pragma once

#include <cstdint>
#include <vector>

#include "src/geometry/octree/residency/ChunkError.hpp"
#include "src/geometry/octree/residency/ChunkKey.hpp"
#include "src/geometry/octree/residency/ChunkPayloadKind.hpp"
#include "src/geometry/octree/residency/ChunkSnapshot.hpp"

// Completion notice for one coalesced load job. All coalesced callers receive
// the same completion with their requestIds listed. On stale rejection or
// failure the snapshot is empty, success is false and the typed error explains
// the reason; the persisted file is never modified by a load.
struct ChunkLoadCompletion {
    ChunkKey key;
    std::uint64_t revision = 0;
    bool success = false;
    bool stale = false;
    bool cancelled = false;
    ChunkPayloadKind kind = ChunkPayloadKind::OctreeGzip;
    std::uint64_t fileBytes = 0;
    std::uint32_t payloadCrc32 = 0;
    ChunkSnapshot snapshot;
    std::vector<std::uint64_t> requestIds;
    ChunkError error;
};
