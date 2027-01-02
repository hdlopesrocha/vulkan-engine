#include "src/world/civilizations/BuildingPlacementTransform.hpp"

#include <cmath>

namespace {

bool finiteVec3(const glm::dvec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool floatRepresentable(const glm::dvec3& v) {
    return std::isfinite(static_cast<float>(v.x)) &&
           std::isfinite(static_cast<float>(v.y)) &&
           std::isfinite(static_cast<float>(v.z));
}

}  // namespace

bool BuildingPlacementTransform::validate(std::string* error) const {
    if (!finiteVec3(translation)) {
        if (error) *error = "placement translation is not finite";
        return false;
    }
    if (!floatRepresentable(translation)) {
        if (error) {
            *error = "placement translation is outside finite float range";
        }
        return false;
    }
    if (!std::isfinite(yawRadians)) {
        if (error) *error = "placement yawRadians is not finite";
        return false;
    }
    if (!std::isfinite(pitchRadians) || !std::isfinite(rollRadians)) {
        if (error) *error = "placement pitch/roll is not finite";
        return false;
    }
    if (pitchRadians != 0.0 || rollRadians != 0.0) {
        if (error) {
            *error =
                "placement pitch/roll rotation is unsupported; only world-Y "
                "yaw + translation are supported (terrain-normal alignment is "
                "not implemented)";
        }
        return false;
    }
    if (!finiteVec3(scale)) {
        if (error) *error = "placement scale is not finite";
        return false;
    }
    if (scale.x != 1.0 || scale.y != 1.0 || scale.z != 1.0) {
        if (error) {
            *error =
                "placement scale is unsupported; only unit scale is supported "
                "because existing SDF shapes/transformations do not represent "
                "non-unit placement scale uniformly";
        }
        return false;
    }
    if (affineSpecified) {
        if (error) {
            *error =
                "arbitrary affine placement is unsupported; provide translation "
                "and yawRadians only";
        }
        return false;
    }
    return true;
}

glm::dvec3 BuildingPlacementTransform::apply(const glm::dvec3& localPoint) const {
    // Match ModelDocument's float-yaw trigonometry exactly so the computed
    // bounds enclose the geometry stamped with the same yaw.
    const float yaw = static_cast<float>(yawRadians);
    const double c = static_cast<double>(std::cos(yaw));
    const double s = static_cast<double>(std::sin(yaw));
    return translation +
           glm::dvec3(c * localPoint.x + s * localPoint.z, localPoint.y,
                      -s * localPoint.x + c * localPoint.z);
}

BuildingPlacementTransform BuildingPlacementTransform::fromTranslationYaw(
    const glm::dvec3& translationValue, double yawRadiansValue) {
    BuildingPlacementTransform transform;
    transform.translation = translationValue;
    transform.yawRadians = yawRadiansValue;
    return transform;
}
