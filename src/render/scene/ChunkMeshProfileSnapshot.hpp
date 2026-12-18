#pragma once

#include <vector>

#include "src/render/scene/ChunkMeshProfile.hpp"
#include "src/render/scene/ChunkMeshProfileAggregate.hpp"

struct ChunkMeshProfileSnapshot {
    std::vector<ChunkMeshProfile> chunks; // sorted by (layer, chunkId)
    ChunkMeshProfileAggregate aggregate;
};
