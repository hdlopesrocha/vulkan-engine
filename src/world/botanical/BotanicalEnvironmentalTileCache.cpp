#include "src/world/botanical/BotanicalEnvironmentalTileCache.hpp"

#include <algorithm>
#include <cmath>

BotanicalEnvironmentalTileCache::BotanicalEnvironmentalTileCache(
    const BotanicalEnvironmentalSettings& settings, float tileSizeMeters,
    int resolution, std::size_t capacity)
    : settings_(settings),
      field_(settings),
      tileSizeMeters_(std::max(tileSizeMeters, 2.0f)),
      resolution_(std::clamp(resolution, 2, 65)),
      capacity_(std::max<std::size_t>(capacity, 1)) {}

std::uint32_t BotanicalEnvironmentalTileCache::quantizeSeason(float seasonProgress) {
    const float wrapped = seasonProgress - std::floor(seasonProgress);
    return static_cast<std::uint32_t>(std::floor(wrapped * 64.0f)) % 64u;
}

std::vector<BotanicalEnvironmentalSample> BotanicalEnvironmentalTileCache::buildTile(
    int tileX, int tileZ, float seasonProgress) const {
    std::vector<BotanicalEnvironmentalSample> samples;
    samples.reserve(static_cast<std::size_t>(resolution_) *
                    static_cast<std::size_t>(resolution_));
    const float step = tileSizeMeters_ / static_cast<float>(resolution_ - 1);
    for (int iz = 0; iz < resolution_; ++iz) {
        const float z = static_cast<float>(tileZ) * tileSizeMeters_ +
                        static_cast<float>(iz) * step;
        for (int ix = 0; ix < resolution_; ++ix) {
            const float x = static_cast<float>(tileX) * tileSizeMeters_ +
                            static_cast<float>(ix) * step;
            samples.push_back(field_.sampleAtSeason(x, z, seasonProgress));
        }
    }
    return samples;
}

const std::vector<BotanicalEnvironmentalSample>&
BotanicalEnvironmentalTileCache::acquireTile(int tileX, int tileZ,
                                             float seasonProgress) {
    const float wrapped = seasonProgress - std::floor(seasonProgress);
    const std::uint32_t bucket = quantizeSeason(wrapped);
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        if (entries_[i].tileX == tileX && entries_[i].tileZ == tileZ &&
            entries_[i].seasonBucket == bucket) {
            ++hits_;
            if (i + 1 != entries_.size()) {
                Entry entry = std::move(entries_[i]);
                entries_.erase(entries_.begin() + static_cast<std::ptrdiff_t>(i));
                entries_.push_back(std::move(entry));
            }
            return entries_.back().samples;
        }
    }
    ++misses_;
    if (entries_.size() >= capacity_) {
        entries_.erase(entries_.begin());
        ++evictions_;
    }
    Entry entry;
    entry.tileX = tileX;
    entry.tileZ = tileZ;
    entry.seasonBucket = bucket;
    entry.samples = buildTile(tileX, tileZ, wrapped);
    entries_.push_back(std::move(entry));
    return entries_.back().samples;
}

bool BotanicalEnvironmentalTileCache::invalidateTile(int tileX, int tileZ) {
    const std::size_t before = entries_.size();
    entries_.erase(
        std::remove_if(entries_.begin(), entries_.end(),
                       [&](const Entry& entry) {
                           return entry.tileX == tileX && entry.tileZ == tileZ;
                       }),
        entries_.end());
    return entries_.size() != before;
}

void BotanicalEnvironmentalTileCache::invalidateAll() { entries_.clear(); }

void BotanicalEnvironmentalTileCache::setSettings(
    const BotanicalEnvironmentalSettings& settings) {
    settings_ = settings;
    field_ = BotanicalEnvironmentalField(settings);
    entries_.clear();
}

std::size_t BotanicalEnvironmentalTileCache::memoryBytes() const {
    std::size_t bytes = 0;
    for (const Entry& entry : entries_)
        bytes += entry.samples.capacity() * sizeof(BotanicalEnvironmentalSample);
    return bytes;
}
