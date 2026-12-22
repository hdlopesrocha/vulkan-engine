#pragma once

#include <array>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/SkeletonBone.hpp"
#include "src/core/character/SkeletonPose.hpp"

// Vulkan-free articulated skeleton. The default constructor builds the
// standing humanoid rest hierarchy (root -> pelvis -> spine/chest/neck/head,
// arms and legs) with joint types and limits.
class CharacterSkeleton {
public:
    CharacterSkeleton();

    const std::vector<SkeletonBone>& bones() const { return bones_; }
    const SkeletonBone* bone(CharacterBoneId id) const;
    const SkeletonBone& boneAt(size_t index) const;
    int indexOf(CharacterBoneId id) const;
    size_t boneCount() const { return bones_.size(); }

    void clampPose(SkeletonPose& pose) const;
    std::array<glm::mat4, kCharacterBoneCount> evaluateWorld(
        const SkeletonPose& pose) const;
    std::array<glm::quat, kCharacterBoneCount> evaluateWorldRotations(
        const SkeletonPose& pose) const;
    glm::vec3 boneWorldPosition(
        const std::array<glm::mat4, kCharacterBoneCount>& world,
        CharacterBoneId id) const;

private:
    void addBone(CharacterBoneId id, int parent,
                 const glm::vec3& restLocalTranslation,
                 const JointConstraint& joint);

    std::vector<SkeletonBone> bones_;
};
