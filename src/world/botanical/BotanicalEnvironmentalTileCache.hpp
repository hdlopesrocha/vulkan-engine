#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/world/botanical/BotanicalEnvironmentalField.hpp"

// Bounded chunk/tile cache for the deterministic botanical environmental
// field. Tile samples use inclusive world-space grids so neighbouring tiles
// agree exactly on shared borders; seasonal queries are cached separately per
// quantized season bucket. No mutable global state is used.
class BotanicalEnvironmentalTileCache {
public:
    BotanicalEnvironmentalTileCache(
        const BotanicalEnvironmentalSettings& settings,
        float tileSizeMeters = 1024.0f, int resolution = 9,
        std::size_t capacity = 32);

    const std::vector<BotanicalEnvironmentalSample>& acquireTile(
        int tileX, int tileZ, float seasonProgress);

    // Incremental invalidation: remove one tile (any season) or all tiles;
    // setSettings() replaces the field and clears the cache.
    bool invalidateTile(int tileX, int tileZ);
    void invalidateAll();
    void setSettings(const BotanicalEnvironmentalSettings& settings);

    const BotanicalEnvironmentalSettings& settings() const { return settings_; }
    float tileSizeMeters() const { return tileSizeMeters_; }
    int resolution() const { return resolution_; }
    std::size_t capacity() const { return capacity_; }
    std::size_t tileCount() const { return entries_.size(); }
    std::size_t hits() const { return hits_; }
    std::size_t misses() const { return misses_; }
    std::size_t evictions() const { return evictions_; }
    std::size_t memoryBytes() const;

private:
    struct Entry {
        int tileX = 0;
        int tileZ = 0;
        std::uint32_t seasonBucket = 0u;
        std::vector<BotanicalEnvironmentalSample> samples;
    };

    static std::uint32_t quantizeSeason(float seasonProgress);
    std::vector<BotanicalEnvironmentalSample> buildTile(int tileX, int tileZ,
                                                        float seasonProgress) const;

    BotanicalEnvironmentalSettings settings_;
    BotanicalEnvironmentalField field_;
    float tileSizeMeters_ = 1024.0f;
    int resolution_ = 9;
    std::size_t capacity_ = 32;
    std::vector<Entry> entries_;
    std::size_t hits_ = 0;
    std::size_t misses_ = 0;
    std::size_t evictions_ = 0;
};
