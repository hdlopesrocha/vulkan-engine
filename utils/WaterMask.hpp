#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include <glm/glm.hpp>

// Georeferenced 1-bit mask for OpenStreetMap inland water: lakes/reservoirs
// and buffered river/stream/canal centrelines.
//
// Unlike ForestMask, every polygon is unioned into the grid. That matters for
// rivers: consecutive OSM way segments and confluences overlap, and an
// even-odd fill would punch holes exactly where two reaches meet. Lake holes
// are not modelled; the extract keeps them for provenance, and the water
// surface is a single union layer.
//
// Fast coverage/statistics view of the extract. The scene loaders stamp the
// retained rings/centrelines as individual water SDFs (scenes/InlandWaterStamp)
// and use this mask only for the reported coverage and feature counts.
class WaterMask {
public:
    WaterMask() = default;
    WaterMask(const glm::vec2 &minXZ, const glm::vec2 &maxXZ, float cellSize);

    // Closed outer ring in world XZ (X = east, Z = south).
    void addPolygon(std::span<const glm::vec2> ring);

    // Buffered polyline. The corridor is a union of segment quads and point
    // squares, so bends and confluences stay connected at the mask resolution.
    void addCorridor(std::span<const glm::vec2> points, float width);

    // Rasterizes every stored ring with a union fill. Safe to call once after
    // the last feature; calling it again rebuilds from the stored rings.
    void build();

    bool contains(float x, float z) const;
    bool contains(const glm::vec2 &xz) const { return contains(xz.x, xz.y); }

    bool empty() const { return cells_.empty() || filled_ == 0; }
    size_t cellCount() const { return filled_; }
    float coverage() const;
    float cellSize() const { return cellSize_; }
    const glm::vec2 &minXZ() const { return minXZ_; }
    const glm::vec2 &maxXZ() const { return maxXZ_; }
    int width() const { return width_; }
    int height() const { return height_; }

private:
    struct Corridor {
        std::vector<glm::vec2> points;
        float halfWidth = 0.0f;
    };

    void addRing(std::span<const glm::vec2> ring);
    void fillPolygon(size_t ring);
    void fillCorridor(const Corridor &corridor);

    glm::vec2 minXZ_{0.0f};
    glm::vec2 maxXZ_{0.0f};
    float cellSize_ = 1.0f;
    int width_ = 0;
    int height_ = 0;
    std::vector<glm::vec2> vertices_;
    std::vector<size_t> ringOffsets_{0};
    std::vector<Corridor> corridors_;
    std::vector<uint8_t> cells_;
    size_t filled_ = 0;
};
