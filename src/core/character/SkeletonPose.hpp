#pragma once

#include <array>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/character/CharacterBoneId.hpp"

// Per-instance dynamic skeletal pose. Root position/rotation are world-space;
// bone rotations/offsets are local to the parent bone rest frame.
struct SkeletonPose {
    glm::vec3 rootPosition{0.0f};
    glm::quat rootRotation{1.0f, 0.0f, 0.0f, 0.0f};
    std::array<glm::quat, kCharacterBoneCount> localRotations;
    std::array<glm::vec3, kCharacterBoneCount> localOffsets;

    SkeletonPose();
};
