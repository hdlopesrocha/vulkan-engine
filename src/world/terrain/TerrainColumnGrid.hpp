#pragma once

#include <cstddef>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingBox.hpp"

class HeightFunction;

// Map-bounded heightfield column grid shared by the Open World terrain
// generators. Samples a HeightFunction over the map XZ rectangle on a regular
// grid (in parallel rows), builds a conservative local slope upper bound and
// answers O(1) bilinear height/slope queries and conservative vertical-gap
// heightfield SDF queries.
class TerrainColumnGrid {
public:
    // Samples heightFunction at every grid node inside mapBounds at
    // columnStep spacing, then builds the slope envelope. Does nothing for
    // non-positive sizes/steps.
    // Optional timing outputs split column height sampling and slope-envelope
    // construction (milliseconds) for diagnostics/benchmarks.
    void bake(const BoundingBox& mapBounds, float columnStep,
              const HeightFunction& heightFunction,
              double* outBakeMs = nullptr,
              double* outSlopeMs = nullptr);

    // Bakes from pre-sampled row-major node heights (row = z, column = x) on
    // the same map-bounded grid, then builds the conservative slope envelope.
    // The vector size must match ceil(width/step)+1 by ceil(depth/step)+1.
    bool bakeFromHeights(const BoundingBox& mapBounds, float columnStep,
                         std::vector<float>&& heights,
                         double* outSlopeMs = nullptr);

    bool empty() const { return heights_.empty(); }
    bool hasSlopeBounds() const { return !slopeMax_.empty(); }

    // Current row-major height field (empty before baking).
    const std::vector<float>& heights() const { return heights_; }

    // Replaces the height field after a spatially limited edit and rebuilds
    // the conservative slope envelope. The new vector must match the baked
    // grid dimensions. Returns false on size mismatch.
    bool replaceHeights(std::vector<float>&& heights,
                        double* outSlopeMs = nullptr);

    // Same as replaceHeights(), but only recomputes the conservative slope
    // envelope nodes whose probe window touches the inclusive node rectangle
    // [minCol..maxCol] x [minRow..maxRow] (row-major Node indices). The height
    // vector must already contain all edited nodes. Used by incremental road
    // terrain updates to keep per-edit work spatially limited.
    bool replaceHeightsInRegion(std::vector<float>&& heights, int minCol,
                                int minRow, int maxCol, int maxRow,
                                double* outSlopeMs = nullptr);

    // Bilinear surface height inside the baked grid. Returns false outside
    // the grid rectangle.
    bool heightAt(float x, float z, float& height) const;

    // Bilinear height and conservative local slope bound inside the grid.
    bool columnAt(float x, float z, float& height, float& slope) const;

    // Conservative signed heightfield distance for a query (x, y, z) inside
    // the baked grid. Negative below the surface, positive above. The slope
    // envelope turns the vertical gap into a lower bound on the true 3D
    // Euclidean distance; the result is clamped to probeRadius() so distant
    // nearest-surface points can never be overestimated.
    float conservativeDistance(float x, float z, float y) const;

    float probeRadius() const { return probeRadius_; }

    // Largest slope bound stored anywhere in the baked grid (useful for the
    // conservative fallback outside the baked rectangle).
    float globalMaxSlope() const { return globalMaxSlope_; }

    int width() const { return gridWidth_; }
    int height() const { return gridHeight_; }
    float step() const { return gridStep_; }

    // Approximate heap/object bytes owned by the baked grid.
    std::size_t memoryBytes() const;

private:
    void bakeSlopeBounds();

    glm::vec2 gridMin_{0.0f};
    float gridStep_ = 0.0f;
    int gridWidth_ = 0;
    int gridHeight_ = 0;
    std::vector<float> heights_;
    // Per-node upper bound on |grad H| in a neighborhood of the grid step
    // scaled probe radius. Used to scale the vertical heightfield gap into a
    // conservative lower bound on the 3D distance to the surface.
    std::vector<float> slopeMax_;
    float probeRadius_ = 0.0f;
    float globalMaxSlope_ = 0.0f;
};
