#pragma once

#include <array>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/SkeletonBone.hpp"
#include "src/core/character/SkeletonPose.hpp"

// Vulkan-free articulated skeleton. The default constructor builds the
// standing 1.75 m humanoid rest hierarchy: the original 18 primary bones
// (root, pelvis, spine/chest/neck/head, arms and legs) plus anatomical detail
// bones (skull/mandible, vertebrae, ribs/sternum, pelvis girdle, long bones,
// carpals/metacarpals/phalanges and tarsals/metatarsals/toe phalanges) with
// joint types, local axes and conservative limits.
class CharacterSkeleton {
public:
    CharacterSkeleton();

    const std::vector<SkeletonBone>& bones() const { return bones_; }
    const SkeletonBone* bone(CharacterBoneId id) const;
    const SkeletonBone& boneAt(size_t index) const;
    int indexOf(CharacterBoneId id) const;
    size_t boneCount() const { return bones_.size(); }

    bool setJointConstraint(CharacterBoneId id, const JointConstraint& joint);
    void clampPose(SkeletonPose& pose) const;
    std::array<glm::mat4, kCharacterBoneCount> evaluateWorld(
        const SkeletonPose& pose) const;
    std::array<glm::quat, kCharacterBoneCount> evaluateWorldRotations(
        const SkeletonPose& pose) const;
    std::array<glm::mat4, kCharacterBoneCount> restWorld() const;
    glm::vec3 boneWorldPosition(
        const std::array<glm::mat4, kCharacterBoneCount>& world,
        CharacterBoneId id) const;
    glm::vec3 boneRestWorldPosition(CharacterBoneId id) const;

private:
    void addBoneAt(CharacterBoneId id, int parent,
                   const glm::vec3& restWorldPosition,
                   const glm::vec3& parentRestWorldPosition,
                   const JointConstraint& joint);

    std::vector<SkeletonBone> bones_;
};
