#pragma once

#include <glm/glm.hpp>

#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"

// Bounded spherical clip around an Earth-fixed region. Inside the sphere it
// delegates to the exact procedural Earth SDF unchanged; outside it returns
// +INFINITY so an existing Octree::apply refines only that regional/local
// sphere and leaves the Level-A global representation as the fallback.
class EarthTerrainRegionSdf : public SignedDistanceFunction {
public:
    EarthTerrainRegionSdf(const SignedDistanceFunction& source,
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
