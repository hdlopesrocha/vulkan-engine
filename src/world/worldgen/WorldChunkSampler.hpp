#pragma once

#include <vector>

#include "src/world/worldgen/WorldGenerationChunkGrid.hpp"
#include "src/world/worldgen/WorldGenerationChunkSample.hpp"
#include "src/world/worldgen/WorldGenerationData.hpp"

// Deterministic chunk sampler over shared world-space generated fields.
// Sampling a chunk depends only on world coordinates and generated data, not
// on which chunks were requested before or on thread order.
class WorldChunkSampler {
public:
    static bool sampleChunk(const WorldGenerationData& data,
                            const WorldGenerationChunkGrid& grid,
                            int chunkX, int chunkZ, int samplesX, int samplesZ,
                            std::vector<WorldGenerationChunkSample>& out);
};
