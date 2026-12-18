#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include <glm/glm.hpp>

// Georeferenced 1-bit area mask used to constrain biome-forest placement to
// OpenStreetMap forest areas.
//
// Rings are world-space XZ polygons filled with the even-odd rule, so
// multipolygons and inner rings (clearings) behave correctly simply by adding
// every ring. `build()` rasterizes them once into a grid covering the crop;
// `contains()` is then a constant-time lookup, which is what the placement
// pass needs over millions of candidate cells.
class ForestMask {
public:
    ForestMask() = default;
    ForestMask(const glm::vec2 &minXZ, const glm::vec2 &maxXZ, float cellSize);

    // Adds one closed-or-open ring in world XZ (X = east, Y = south). Rings may
    // be added in any order and orientation.
    void addRing(std::span<const glm::vec2> ring);

    // Rasterizes every ring into the occupancy grid. Safe to call once after
    // the last ring; calling it again rebuilds from the stored rings.
    void build();

    bool contains(float x, float z) const;
    bool contains(const glm::vec2 &xz) const { return contains(xz.x, xz.y); }

    // Fraction of woodland cells inside the axis-aligned world square centred
    // on (x, z) with half-extent `radius`. O(1): the mask keeps a summed-area
    // table over the raster. Placement uses it as the local woodland density,
    // so the scene forest mirrors the OSM cover instead of spreading evenly.
    float coverage(float x, float z, float radius) const;
    float coverage(const glm::vec2 &xz, float radius) const {
        return coverage(xz.x, xz.y, radius);
    }

    bool empty() const { return cells_.empty(); }
    size_t ringCount() const { return ringOffsets_.size() - 1; }
    size_t cellCount() const { return filled_; }
    float coverage() const;
    float cellSize() const { return cellSize_; }
    const glm::vec2 &minXZ() const { return minXZ_; }
    const glm::vec2 &maxXZ() const { return maxXZ_; }
    int width() const { return width_; }
    int height() const { return height_; }

private:
    glm::vec2 minXZ_{0.0f};
    glm::vec2 maxXZ_{0.0f};
    float cellSize_ = 1.0f;
    int width_ = 0;
    int height_ = 0;
    std::vector<glm::vec2> vertices_;    // all rings, flattened
    std::vector<size_t> ringOffsets_{0}; // ring i is [offsets[i], offsets[i+1])
    std::vector<uint8_t> cells_;         // width * height occupancy
    // Summed-area table over `cells_` with a (width+1) * (height+1) stride, so
    // any rectangle sum is four lookups. Built with `cells_`.
    std::vector<uint64_t> integral_;
    size_t filled_ = 0;
};
