#include "src/core/character/SkeletonPose.hpp"

SkeletonPose::SkeletonPose() {
    for (size_t i = 0; i < kCharacterBoneCount; ++i) {
        localRotations[i] = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        localOffsets[i] = glm::vec3(0.0f);
    }
}
