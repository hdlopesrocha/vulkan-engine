#pragma once

#include <cstddef>
#include <cstdint>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/worldgen/WorldGenerationRegion.hpp"

// Deterministic chunk partition of a world XZ extent. Chunk membership and
// bounds depend only on world coordinates, map bounds and chunk size, so
// request order/thread scheduling cannot change results.
class WorldGenerationChunkGrid {
public:
    WorldGenerationChunkGrid();
    WorldGenerationChunkGrid(const BoundingBox& bounds, float chunkSizeMeters);

    bool valid() const { return valid_; }
    const BoundingBox& bounds() const { return bounds_; }
    float chunkSizeMeters() const { return chunkSize_; }
    int chunkCountX() const { return countX_; }
    int chunkCountZ() const { return countZ_; }
    std::size_t chunkCount() const {
        return static_cast<std::size_t>(countX_) *
               static_cast<std::size_t>(countZ_);
    }

    bool chunkCoordAt(float x, float z, int& chunkX, int& chunkZ) const;
    bool chunkIndexAt(float x, float z, std::size_t& index) const;
    bool chunkBounds(int chunkX, int chunkZ, WorldGenerationRegion& out) const;
    bool chunkBoundsByIndex(std::size_t index, WorldGenerationRegion& out) const;

private:
    BoundingBox bounds_;
    float chunkSize_ = 512.0f;
    int countX_ = 0;
    int countZ_ = 0;
    bool valid_ = false;
};
