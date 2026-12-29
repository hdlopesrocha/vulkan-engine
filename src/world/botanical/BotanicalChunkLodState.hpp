#pragma once

#include <cstdint>

#include <glm/glm.hpp>

#include "src/world/botanical/BotanicalLodLevel.hpp"

// Residency and representation state of one streamed botanical vegetation
// chunk. Content hashes are deterministic functions of chunk coordinates and
// world seed, so unload/reload never randomizes vegetation.
struct BotanicalChunkLodState {
    int chunkX = 0;
    int chunkZ = 0;
    glm::vec3 center{0.0f};
    float extent = 100.0f;
    BotanicalLodLevel level = BotanicalLodLevel::Near;
    bool visible = true;
    float distance = 0.0f;
    float projectedSize = 0.0f;
    float crossFade = 0.0f;
    float densityScale = 1.0f;
    std::uint64_t contentHash = 0u;
    std::uint32_t detailedCount = 0u;
    std::uint32_t intermediateCount = 0u;
    std::uint32_t farCount = 0u;
    std::uint32_t aggregateCount = 0u;
    std::uint64_t memoryBytes = 0u;
    std::uint64_t lastSeenFrame = 0u;
};
