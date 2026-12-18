#pragma once
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/geometry/sdf/core/HeightFieldSurface.hpp"
#include <glm/glm.hpp>

class HeightMap;

// Infinite heightfield SDF: the terrain surface and its solid (everything
// below the sheet) extend without bounds. There is no built-in clamp; callers
// limit it to a region by composing an intersection with a finite shape
// (e.g. IntersectedDistanceFunction with a box or sphere).
class HeightMapDistanceFunction : public SignedDistanceFunction, public HeightFieldSurface {
public:
    HeightMap * map;
    explicit HeightMapDistanceFunction(HeightMap * map_);
    virtual ~HeightMapDistanceFunction() = default;
    float distance(const glm::vec3 &p) const override;
    HeightFieldColumn sampleColumn(float x, float z) const override;
    float distanceFromColumn(const glm::vec3 &p, const HeightFieldColumn &column) const override;
    glm::vec3 getCenter() const override;

    bool isInfinite() const override { return true; }
    const HeightFieldSurface * heightFieldSurface() const override { return this; }

    // The solid is unbounded: any cube can cross the sheet and no finite cube
    // contains the whole solid.
    ContainmentType check(const BoundingCube &cube) const override;
    bool isContained(const BoundingCube &cube) const override;
};
