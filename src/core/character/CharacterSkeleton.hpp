#pragma once

#include <array>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/SkeletonBone.hpp"
#include "src/core/character/SkeletonPose.hpp"
#include "src/core/character/SkeletalMorphology.hpp"

// Vulkan-free articulated skeleton. The default constructor builds the
// standing 1.75 m humanoid rest hierarchy: the original 18 primary bones
// (root, pelvis, spine/chest/neck/head, arms and legs) plus anatomical detail
// bones (skull/mandible, vertebrae, ribs/sternum, pelvis girdle, long bones,
// carpals/metacarpals/phalanges and tarsals/metatarsals/toe phalanges) with
// joint types, local axes and conservative limits.
class CharacterSkeleton {
public:
    // Neutral 1.75 m calibrated skeleton (backward-compatible baseline).
    CharacterSkeleton();
    // Morphology- and stature-calibrated skeleton: joint and bone rest
    // positions follow the centralized skeletal anthropometric profile.
    CharacterSkeleton(const SkeletalMorphology& morphology,
                      float statureMeters = 1.75f);

    const SkeletalMorphology& morphology() const { return morphology_; }
    float statureMeters() const { return statureMeters_; }
    // Map a neutral calibrated 1.75 m rest point into this skeleton's rest
    // space (matches CharacterAnatomyBuilder soft-tissue/landmark warping).
    glm::vec3 warpNeutralRestPoint(CharacterRegion region,
                                   const glm::vec3& neutralPoint,
                                   CharacterBoneId bone = CharacterBoneId::Root) const;
    glm::vec3 warpNeutralPointForBone(CharacterBoneId bone,
                                      const glm::vec3& neutralPoint) const;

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
    glm::mat4 boneWorldTransform(
        const std::array<glm::mat4, kCharacterBoneCount>& world,
        CharacterBoneId id) const;
    glm::vec3 boneLocalPointToWorld(
        const std::array<glm::mat4, kCharacterBoneCount>& world,
        CharacterBoneId id, const glm::vec3& localPoint) const;
    glm::vec3 worldPointToBoneLocal(
        const std::array<glm::mat4, kCharacterBoneCount>& world,
        CharacterBoneId id, const glm::vec3& worldPoint) const;
    std::array<glm::mat4, kCharacterBoneCount> evaluateBoneDeltas(
        const SkeletonPose& pose) const;
    glm::vec3 boneRestWorldPosition(CharacterBoneId id) const;
    glm::vec3 designBoneRestPosition(CharacterBoneId id) const;
    // Map a legacy 1.86 m-authored rest-space point onto the calibrated 1.75 m
    // anthropometric rest skeleton (uniform stature scale plus arm/hand and
    // foot segment calibration). Used for skeleton rest construction and
    // for landmark conversion so authored landmarks stay on the body surface.
    static glm::vec3 calibratedRestPoint(CharacterBoneId bone,
                                         const glm::vec3& point);
    static glm::vec3 calibratedRegionPoint(CharacterRegion region,
                                           const glm::vec3& point);
    static constexpr float statureScale() { return 1.75f / 1.857f; }

private:
    void addBoneAt(CharacterBoneId id, int parent,
                   const glm::vec3& restWorldPosition,
                   const glm::vec3& parentRestWorldPosition,
                   const JointConstraint& joint);

    void build(const SkeletalMorphology& morphology, float statureMeters);
    std::vector<SkeletonBone> bones_;
    std::array<glm::vec3, kCharacterBoneCount> restDesign_{};
    SkeletalMorphology morphology_{};
    float statureMeters_ = 1.75f;
};
