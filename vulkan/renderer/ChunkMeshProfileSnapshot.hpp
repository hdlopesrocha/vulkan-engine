#pragma once

#include <vector>

#include "ChunkMeshProfile.hpp"
#include "ChunkMeshProfileAggregate.hpp"

struct ChunkMeshProfileSnapshot {
    std::vector<ChunkMeshProfile> chunks; // sorted by (layer, chunkId)
    ChunkMeshProfileAggregate aggregate;
};
