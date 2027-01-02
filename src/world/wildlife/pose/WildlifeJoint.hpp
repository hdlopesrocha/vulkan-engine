#pragma once

#include <cstdint>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/world/wildlife/anatomy/WildlifeLimbPairId.hpp"
#include "src/world/wildlife/pose/WildlifeJointRole.hpp"

// One bounded semantic joint. Local/world rotations are stored explicitly;
// world = parent.world * local where local maps rest-space offsets to posed
// space (translation included). Parent index 255 marks the root.
inline constexpr std::uint8_t kWildlifePoseNoParent = 255u;

struct WildlifeJoint {
    WildlifeJointRole role = WildlifeJointRole::Root;
    std::uint8_t limbPair = 0u;
    WildlifeLimbPairId limbId = WildlifeLimbPairId::Fore;
    std::uint8_t segment = 0u;
    std::int8_t side = 0; // +1 on +Z side, -1 on -Z side, 0 centered/group
    std::uint8_t parent = kWildlifePoseNoParent;
    bool active = false;

    glm::vec3 restPivot{0.0f}; // rest local-space pivot metres (diagnostic)
    glm::quat localRotation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 localTranslation{0.0f};
    glm::quat worldRotation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 worldTranslation{0.0f};

    // Per-axis local Euler rotation limits in degrees (same ordering as
    // WildlifeEllipsoidPart::eulerDeg: x=roll, y=yaw, z=pitch).
    glm::vec3 limitMinDeg{-180.0f};
    glm::vec3 limitMaxDeg{180.0f};

    glm::vec3 applyPoint(const glm::vec3& p) const {
        return worldRotation * p + worldTranslation;
    }
    glm::vec3 applyVector(const glm::vec3& v) const {
        return worldRotation * v;
    }
};
