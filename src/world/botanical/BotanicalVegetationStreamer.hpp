#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/botanical/BotanicalChunkLodState.hpp"
#include "src/world/botanical/BotanicalLodPolicy.hpp"

// Chunk-streaming manager for multi-scale vegetation. Keeps compact resident
// chunk descriptors, selects near/intermediate/far/aggregate LODs with
// hysteresis, bounds residency by count/memory and preserves deterministic
// species/content identities across eviction/reload.
class BotanicalVegetationStreamer {
public:
    BotanicalVegetationStreamer(BotanicalLodPolicy policy = {},
                                float regionSize = 64.0f,
                                std::size_t maxResidentChunks = 64,
                                std::uint64_t worldSeed = 1u);

    void update(const glm::vec3& cameraPosition,
                const glm::vec3& viewDirection, float verticalFovDeg,
                float viewportHeightPixels);
    void clear();

    const std::vector<BotanicalChunkLodState>& chunks() const { return chunks_; }
    const BotanicalChunkLodState* findChunk(int chunkX, int chunkZ) const;
    std::uint64_t contentHashFor(int chunkX, int chunkZ) const;
    std::uint64_t frame() const { return frame_; }
    const BotanicalLodPolicy& policy() const { return policy_; }
    float regionSize() const { return regionSize_; }
    std::size_t maxResidentChunks() const { return maxResidentChunks_; }
    std::size_t residentCount() const { return chunks_.size(); }
    std::uint64_t totalMemoryBytes() const;
    std::uint64_t detailedInstanceCount() const;
    std::uint64_t intermediateInstanceCount() const;
    std::uint64_t farInstanceCount() const;
    std::uint64_t aggregateInstanceCount() const;

private:
    BotanicalLodPolicy policy_;
    float regionSize_ = 64.0f;
    std::size_t maxResidentChunks_ = 64;
    std::uint64_t worldSeed_ = 1u;
    std::uint64_t frame_ = 0u;
    std::vector<BotanicalChunkLodState> chunks_;
};
