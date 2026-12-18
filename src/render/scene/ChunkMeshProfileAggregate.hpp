#pragma once

#include <cstddef>
#include <cstdint>

#include "src/render/scene/ChunkMeshProfile.hpp"
#include "src/render/scene/ChunkMeshUtilizationStats.hpp"

struct ChunkMeshProfileAggregate {
    size_t chunks = 0;
    size_t built = 0;
    size_t empty = 0;
    size_t failed = 0;
    size_t overflowChunks = 0;
    size_t lowUtilizationChunks = 0; // built, combined utilization < 25 %

    uint64_t crossEdges = 0;
    uint64_t vertexCapacity = 0;
    uint64_t indexCapacity = 0;
    uint64_t vertexCount = 0;
    uint64_t indexCount = 0;

    // Aggregate utilization is computed from the totals, not averaged from
    // per-chunk percentages.
    double vertexUtilization = 0.0;
    double indexUtilization = 0.0;
    double combinedUtilization = 0.0;

    ChunkMeshUtilizationStats vertexStats;
    ChunkMeshUtilizationStats indexStats;
    ChunkMeshUtilizationStats combinedStats;
};
