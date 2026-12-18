#pragma once
#include "src/core/math/Common.hpp"
#include "src/core/math/geometry/BoundingVolume.hpp"

class BoundingSphere : public BoundingVolume {
public:
    glm::vec3 center;
    float radius;
    BoundingSphere();
    BoundingSphere(glm::vec3 center_, float radius_);
    bool contains(const glm::vec3 &point) const;
    ContainmentType test(const AbstractBoundingBox& cube) const;
    bool intersects(const AbstractBoundingBox& cube) const;
};

 
