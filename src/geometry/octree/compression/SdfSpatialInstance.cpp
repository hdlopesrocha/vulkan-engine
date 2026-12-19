#include "src/geometry/octree/compression/SdfSpatialInstance.hpp"

#include <algorithm>
#include <cmath>

glm::vec3 SdfSpatialInstance::localToWorld(const glm::vec3& local) const {
    const glm::quat q = glm::normalize(rotation);
    return position + glm::mat3_cast(q) * (local * scale);
}

glm::vec3 SdfSpatialInstance::worldToLocal(const glm::vec3& world) const {
    const glm::quat q = glm::conjugate(glm::normalize(rotation));
    const glm::vec3 rotated = glm::mat3_cast(q) * (world - position);
    return rotated / glm::max(glm::abs(scale), glm::vec3(1.0e-6f));
}

float SdfSpatialInstance::minimumScale() const {
    const glm::vec3 s = glm::abs(scale);
    return std::max(1.0e-6f, std::min(s.x, std::min(s.y, s.z)));
}

float SdfSpatialInstance::maximumScale() const {
    const glm::vec3 s = glm::abs(scale);
    return std::max(1.0e-6f, std::max(s.x, std::max(s.y, s.z)));
}

float SdfSpatialInstance::conservativeWorldDistance(float localDistance) const {
    // For non-uniform scaling the coordinate transform alone does not preserve
    // signed distances. Using the minimum axis scale yields a conservative
    // lower bound whenever the local field has a bounded gradient up to its
    // declared Lipschitz constant; uniform scaling is exact for a unit SDF.
    return localDistance * minimumScale();
}

glm::vec3 SdfSpatialInstance::worldNormalFromLocal(const glm::vec3& localNormal) const {
    const glm::quat q = glm::normalize(rotation);
    const glm::vec3 s = glm::max(glm::abs(scale), glm::vec3(1.0e-6f));
    const glm::vec3 n = glm::mat3_cast(q) * (localNormal / s);
    const float len = glm::length(n);
    return len > 1.0e-8f ? n / len : glm::vec3(0.0f, 1.0f, 0.0f);
}
