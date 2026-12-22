#pragma once

#include <glm/glm.hpp>

#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/JointConstraint.hpp"

// Rest-pose definition of one skeletal bone relative to its parent. Local
// offsets/rotations are applied by CharacterSkeleton::evaluateWorld().
struct SkeletonBone {
    CharacterBoneId id = CharacterBoneId::Root;
    int parent = -1;
    glm::vec3 restLocalTranslation{0.0f};
    JointConstraint joint;
};
