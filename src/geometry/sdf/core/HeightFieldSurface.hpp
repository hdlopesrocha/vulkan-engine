#pragma once
#include <glm/glm.hpp>

#include "src/core/math/HeightFieldColumn.hpp"

// Capability interface for heightfield-backed signed distance functions: the
// expensive terrain data depends only on (x, z), even when the infinite
// heightfield is clipped by a composed intersection (box, sphere, ...). The
// octree caches one column per (x, z) per apply (ShapeSdfCache), so the height
// function runs once per column instead of once per 3D query;
// distanceFromColumn() then applies the cheap y term and any clip distance.
class HeightFieldSurface {
public:
    virtual ~HeightFieldSurface() = default;
    // Expensive: terrain height and normal at (x, z).
    virtual HeightFieldColumn sampleColumn(float x, float z) const = 0;
    // Cheap: signed distance from p to the surface, given the column sample
    // at (p.x, p.z).
    virtual float distanceFromColumn(const glm::vec3 &p, const HeightFieldColumn &column) const = 0;
};
