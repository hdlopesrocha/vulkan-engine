#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/character/JointType.hpp"

// Local-frame joint limits and soft-tissue response parameters. Limits are
// Euler degrees around the bone local X/Y/Z axes; clampRotation() is a
// conservative projection used by the CPU pose solver before world evaluation.
// rotationAxis is the anatomical primary flexion axis in bone-local space and
// is exposed for joint-axis visualization (default local +X).
struct JointConstraint {
    JointType type = JointType::BallAndSocket;
    bool constrained = false;
    glm::vec3 limitMinDeg{-180.0f, -180.0f, -180.0f};
    glm::vec3 limitMaxDeg{180.0f, 180.0f, 180.0f};
    float stiffness = 1.0f;
    float damping = 0.1f;
    glm::vec3 rotationAxis{1.0f, 0.0f, 0.0f};

    void sanitize();
    glm::quat clampRotation(const glm::quat& localRotation) const;
};
