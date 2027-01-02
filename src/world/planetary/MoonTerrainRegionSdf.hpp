#pragma once

#include <glm/glm.hpp>

#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"

// Bounded spherical clip around a Moon-local region. Inside the sphere it
// delegates to the exact lunar SDF unchanged; outside it returns +INFINITY so
// an existing Octree::apply only refines the local region and leaves coarse
// nodes elsewhere untouched. This is the regional refinement wrapper used by
// the persistent lunar octree; it never creates triangle geometry.
class MoonTerrainRegionSdf : public SignedDistanceFunction {
public:
    MoonTerrainRegionSdf(const SignedDistanceFunction& source,
                         const glm::vec3& center, float radiusMeters);

    float distance(const glm::vec3& p) const override;
    ContainmentType check(const BoundingCube& cube) const override;
    bool isInfinite() const override { return true; }
    bool isContained(const BoundingCube& cube) const override;

    const glm::vec3& center() const { return center_; }
    float radiusMeters() const { return radiusSquared_ > 0.0f ? radius_ : 0.0f; }
    bool containsPoint(const glm::vec3& p) const;

private:
    const SignedDistanceFunction& source_;
    glm::vec3 center_{0.0f};
    float radius_ = 0.0f;
    float radiusSquared_ = 0.0f;
};
