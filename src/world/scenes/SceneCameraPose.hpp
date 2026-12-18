#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

// Optional camera pose supplied by a scene loader. valid == false keeps the
// application's current camera (and an explicit VULKAN_CAMERA override always
// wins). farPlane > 0 also applies a scene-specific camera far plane, which a
// large-scale scene needs so its own geometry is not clipped.
struct SceneCameraPose {
    bool valid = false;
    glm::vec3 position{0.0f};
    glm::quat orientation{1.0f, 0.0f, 0.0f, 0.0f};
    float farPlane = 0.0f;
};

// Euler helper matching src/core/math/Math::eulerToQuat (yaw -> pitch -> roll).
inline SceneCameraPose makeSceneCameraPose(const glm::vec3 &position,
                                           float yawDeg, float pitchDeg,
                                           float rollDeg = 0.0f) {
    const glm::quat qYaw =
        glm::angleAxis(glm::radians(yawDeg), glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::quat qPitch =
        glm::angleAxis(glm::radians(pitchDeg), glm::vec3(1.0f, 0.0f, 0.0f));
    const glm::quat qRoll =
        glm::angleAxis(glm::radians(rollDeg), glm::vec3(0.0f, 0.0f, 1.0f));
    SceneCameraPose pose;
    pose.valid = true;
    pose.position = position;
    pose.orientation = qYaw * qPitch * qRoll;
    return pose;
}
