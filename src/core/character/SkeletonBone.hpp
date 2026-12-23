#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/JointConstraint.hpp"

// Rest-pose definition of one skeletal bone relative to its parent. Local
// offsets/rotations are applied by CharacterSkeleton::evaluateWorld().
// restLocalRotation is identity for all default human bones so legacy poses
// remain bit-compatible; non-identity frames are available to future rigs.
struct SkeletonBone {
    CharacterBoneId id = CharacterBoneId::Root;
    int parent = -1;
    glm::vec3 restLocalTranslation{0.0f};
    glm::quat restLocalRotation{1.0f, 0.0f, 0.0f, 0.0f};
    JointConstraint joint;
};
