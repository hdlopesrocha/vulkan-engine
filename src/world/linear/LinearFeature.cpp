#include "src/world/linear/LinearFeature.hpp"

#include <algorithm>
#include <cmath>

namespace {

bool finiteVec3(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

} // namespace

void LinearFeature::sanitize() {
    if (name.empty()) name = "Feature";
    const int typeValue = static_cast<int>(type);
    if (typeValue < 0 || typeValue >= static_cast<int>(LinearFeatureType::Count))
        type = LinearFeatureType::SecondaryRoad;
    style.sanitize();

    std::vector<LinearFeatureControlPoint> cleaned;
    cleaned.reserve(controlPoints.size());
    for (LinearFeatureControlPoint point : controlPoints) {
        if (!finiteVec3(point.position)) continue;
        point.position.y = std::isfinite(point.position.y) ? point.position.y : 0.0f;
        point.width = std::isfinite(point.width) ? std::max(point.width, 0.0f) : 0.0f;
        if (!finiteVec3(point.up) || glm::dot(point.up, point.up) < 1.0e-8f)
            point.up = glm::vec3(0.0f, 1.0f, 0.0f);
        else
            point.up = glm::normalize(point.up);
        if (!std::isfinite(point.elevation)) {
            point.hasElevationConstraint = false;
            point.elevation = 0.0f;
        }
        // Drop duplicate/near-duplicate consecutive XZ points deterministically.
        if (!cleaned.empty()) {
            const glm::vec2 a(cleaned.back().position.x, cleaned.back().position.z);
            const glm::vec2 b(point.position.x, point.position.z);
            if (glm::distance(a, b) < 0.05f) continue;
        }
        cleaned.push_back(point);
    }
    controlPoints = std::move(cleaned);
}
