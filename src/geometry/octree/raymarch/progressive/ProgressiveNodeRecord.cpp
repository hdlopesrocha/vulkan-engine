#include "src/geometry/octree/raymarch/progressive/ProgressiveNodeRecord.hpp"

#include <cmath>
#include <limits>

namespace {

void setDiagnostic(ProgressiveDiagnostic* diagnostic, ProgressiveStatus status) {
    if (diagnostic) {
        diagnostic->clear();
        diagnostic->status = status;
    }
}

bool finiteVec3(const glm::vec3& value) {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

bool finiteVec2(const glm::vec2& value) {
    return std::isfinite(value.x) && std::isfinite(value.y);
}

}  // namespace

ProgressiveStatus ProgressiveNodeRecord::validate(
    ProgressiveDiagnostic* diagnostic) const {
    if (sourceType != SpaceType::Surface) {
        setDiagnostic(diagnostic, ProgressiveStatus::InvalidRecord);
        return ProgressiveStatus::InvalidRecord;
    }
    if (!finiteVec3(cubeMin) || !std::isfinite(cubeSize) || cubeSize <= 0.0f) {
        setDiagnostic(diagnostic, ProgressiveStatus::InvalidBounds);
        return ProgressiveStatus::InvalidBounds;
    }
    if (!finiteVec3(hsv) || !finiteVec2(uvData) ||
        !std::isfinite(inverseLipschitz)) {
        setDiagnostic(diagnostic, ProgressiveStatus::NonFiniteRecord);
        return ProgressiveStatus::NonFiniteRecord;
    }
    for (float value : sdf) {
        if (std::isnan(value) || value == -std::numeric_limits<float>::infinity()) {
            setDiagnostic(diagnostic, ProgressiveStatus::NonFiniteRecord);
            return ProgressiveStatus::NonFiniteRecord;
        }
        // +INFINITY is the existing documented RM_INF missing-corner sentinel.
    }
    setDiagnostic(diagnostic, ProgressiveStatus::Ok);
    return ProgressiveStatus::Ok;
}
