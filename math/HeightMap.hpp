#pragma once
#include <glm/glm.hpp>
#include "geometry/BoundingBox.hpp"
#include "HeightFieldColumn.hpp"
#include "HeightFunction.hpp"

class HeightMap: public BoundingBox  {
public:
    using BoundingBox::BoundingBox;
private:
    float step;
    const HeightFunction &func;
public:
    HeightMap(const HeightFunction &func_, BoundingBox box, float step_);
    // Expensive: terrain height + unit normal at (x, z).
    HeightFieldColumn sampleColumn(float x, float z) const;
    // Cheap: signed distance from p to the surface, given its column sample.
    float distance(const glm::vec3 p, const HeightFieldColumn &column) const;
    float distance(const glm::vec3 p) const;
};
