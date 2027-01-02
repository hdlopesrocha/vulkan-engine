#include "src/world/planetary/EarthTerrainRegionSdf.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "src/core/math/geometry/BoundingCube.hpp"

EarthTerrainRegionSdf::EarthTerrainRegionSdf(const SignedDistanceFunction& source,
                                             const glm::vec3& center,
                                             float radiusMeters)
    : source_(source), center_(center) {
    if (std::isfinite(radiusMeters) && radiusMeters > 0.0f) {
        radius_ = radiusMeters;
        radiusSquared_ = radiusMeters * radiusMeters;
    }
    m_center = center_;
    m_sphere = BoundingSphere(center_, radius_);
}

bool EarthTerrainRegionSdf::containsPoint(const glm::vec3& p) const {
    if (radiusSquared_ <= 0.0f) return false;
    const glm::vec3 d = p - center_;
    return glm::dot(d, d) <= radiusSquared_;
}

float EarthTerrainRegionSdf::distance(const glm::vec3& p) const {
    if (!containsPoint(p)) return std::numeric_limits<float>::infinity();
    return source_.distance(p);
}

ContainmentType EarthTerrainRegionSdf::check(const BoundingCube& cube) const {
    if (radiusSquared_ <= 0.0f) return ContainmentType::Disjoint;
    const glm::vec3 cubeMin = cube.getMin();
    const glm::vec3 cubeMax = cube.getMax();
    const glm::vec3 closest(
        std::clamp(center_.x, cubeMin.x, cubeMax.x),
        std::clamp(center_.y, cubeMin.y, cubeMax.y),
        std::clamp(center_.z, cubeMin.z, cubeMax.z));
    const glm::vec3 d = closest - center_;
    if (glm::dot(d, d) > radiusSquared_) return ContainmentType::Disjoint;
    return ContainmentType::Intersects;
}

bool EarthTerrainRegionSdf::isContained(const BoundingCube& cube) const {
    (void)cube;
    return true;
}
