#include "src/core/character/JointConstraint.hpp"

#include <algorithm>
#include <cmath>

void JointConstraint::sanitize() {
    for (int axis = 0; axis < 3; ++axis) {
        if (!std::isfinite(limitMinDeg[axis])) limitMinDeg[axis] = -180.0f;
        if (!std::isfinite(limitMaxDeg[axis])) limitMaxDeg[axis] = 180.0f;
        if (limitMinDeg[axis] > limitMaxDeg[axis])
            std::swap(limitMinDeg[axis], limitMaxDeg[axis]);
        limitMinDeg[axis] = std::clamp(limitMinDeg[axis], -360.0f, 360.0f);
        limitMaxDeg[axis] = std::clamp(limitMaxDeg[axis], -360.0f, 360.0f);
    }
    if (!std::isfinite(stiffness)) stiffness = 1.0f;
    if (!std::isfinite(damping)) damping = 0.1f;
    stiffness = std::max(stiffness, 0.0f);
    damping = std::max(damping, 0.0f);
    for (int axis = 0; axis < 3; ++axis) {
        if (!std::isfinite(rotationAxis[axis])) rotationAxis[axis] = 0.0f;
    }
    const float axisLength = glm::length(rotationAxis);
    if (axisLength > 1.0e-6f) {
        rotationAxis /= axisLength;
    } else {
        rotationAxis = glm::vec3(1.0f, 0.0f, 0.0f);
    }
}

glm::quat JointConstraint::clampRotation(const glm::quat& localRotation) const {
    if (!constrained) return glm::normalize(localRotation);
    // Decompose as yaw (Y) * pitch (X) * roll (Z) and clamp each Euler angle.
    const glm::vec3 euler = glm::eulerAngles(glm::normalize(localRotation));
    const float pitchDeg = glm::degrees(euler.x);
    const float yawDeg = glm::degrees(euler.y);
    const float rollDeg = glm::degrees(euler.z);
    const float clampPitch = std::clamp(pitchDeg, limitMinDeg.x, limitMaxDeg.x);
    const float clampYaw = std::clamp(yawDeg, limitMinDeg.y, limitMaxDeg.y);
    const float clampRoll = std::clamp(rollDeg, limitMinDeg.z, limitMaxDeg.z);
    const glm::quat qYaw =
        glm::angleAxis(glm::radians(clampYaw), glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::quat qPitch =
        glm::angleAxis(glm::radians(clampPitch), glm::vec3(1.0f, 0.0f, 0.0f));
    const glm::quat qRoll =
        glm::angleAxis(glm::radians(clampRoll), glm::vec3(0.0f, 0.0f, 1.0f));
    return glm::normalize(qYaw * qPitch * qRoll);
}
