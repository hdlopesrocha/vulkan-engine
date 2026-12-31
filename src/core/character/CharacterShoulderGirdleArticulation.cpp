#include "src/core/character/CharacterShoulderGirdleArticulation.hpp"

#include <algorithm>
#include <cmath>

#include <glm/gtc/constants.hpp>
#include <glm/gtx/quaternion.hpp>

#include "src/core/character/CharacterShoulderGirdleLandmarks.hpp"

namespace {

glm::quat rotationAbout(const glm::quat& base, float angleRadians,
                        const glm::vec3& axis) {
    if (std::abs(angleRadians) < 1.0e-9f) return glm::normalize(base);
    return glm::normalize(glm::angleAxis(angleRadians, axis) * base);
}

}  // namespace

void CharacterShoulderGirdleArticulation::alignGlenohumeralJoint(
    const CharacterSkeleton& skeleton, const CharacterAnatomyProfile& profile,
    SkeletonPose& pose, bool left, bool right) {
    const auto rest = skeleton.restWorld();
    const auto layout = CharacterShoulderGirdleLandmarks::build(skeleton,
                                                                profile);
    for (int si = 0; si < 2; ++si) {
        const bool isLeft = si == 0;
        if ((isLeft && !left) || (!isLeft && !right)) continue;
        const auto& side = layout.sides[static_cast<size_t>(si)];
        const CharacterBoneId scap = side.scapula;
        const CharacterBoneId shoulder =
            isLeft ? CharacterBoneId::LeftShoulder
                   : CharacterBoneId::RightShoulder;
        const auto world = skeleton.evaluateWorld(pose);
        const glm::mat4 scapDelta =
            world[static_cast<size_t>(scap)] *
            glm::inverse(rest[static_cast<size_t>(scap)]);
        const glm::vec3 target = glm::vec3(
            scapDelta *
            glm::vec4(side.glenoidSocketCenter, 1.0f));
        const glm::vec3 localHead = glm::vec3(
            glm::inverse(rest[static_cast<size_t>(shoulder)]) *
            glm::vec4(side.humeralHeadCenter, 1.0f));
        const glm::vec3 currentHead = glm::vec3(
            world[static_cast<size_t>(shoulder)] *
            glm::vec4(localHead, 1.0f));
        const SkeletonBone* bone = skeleton.bone(shoulder);
        if (!bone || bone->parent < 0 ||
            static_cast<size_t>(bone->parent) >= kCharacterBoneCount)
            continue;
        const glm::mat3 parentRot =
            glm::mat3(world[static_cast<size_t>(bone->parent)]);
        const glm::mat3 parentRotation = glm::mat3(
            glm::normalize(glm::quat_cast(glm::mat3(
                glm::normalize(parentRot[0]), glm::normalize(parentRot[1]),
                glm::normalize(parentRot[2])))));
        const glm::vec3 deltaParent = glm::transpose(parentRotation) *
                                      (target - currentHead);
        pose.localOffsets[static_cast<size_t>(shoulder)] += deltaParent;
    }
}

SkeletonPose CharacterShoulderGirdleArticulation::apply(
    const CharacterSkeleton& skeleton, const CharacterAnatomyProfile& profile,
    const SkeletonPose& basePose, const ShoulderGirdleMotion& motion,
    bool left, bool right) {
    SkeletonPose pose = basePose;
    const float elev = motion.elevationDeg;
    const float protract = motion.protractionDeg;
    const float upward = motion.upwardRotationDeg;
    const float flex = motion.flexionDeg;
    const float abd = motion.abductionDeg;
    const float internal = motion.internalRotationDeg;
    for (int si = 0; si < 2; ++si) {
        const bool isLeft = si == 0;
        if ((isLeft && !left) || (!isLeft && !right)) continue;
        const float s = isLeft ? 1.0f : -1.0f;
        const CharacterBoneId clav = isLeft ? CharacterBoneId::LeftClavicle
                                            : CharacterBoneId::RightClavicle;
        const CharacterBoneId scap = isLeft ? CharacterBoneId::LeftScapula
                                            : CharacterBoneId::RightScapula;
        const CharacterBoneId shoulder =
            isLeft ? CharacterBoneId::LeftShoulder
                   : CharacterBoneId::RightShoulder;
        // Clavicle: elevation about the AP (Z) axis, protraction about the
        // vertical (Y) axis; scapula shares elevation/protraction rhythm plus
        // its upward rotation.
        pose.localRotations[static_cast<size_t>(clav)] = rotationAbout(
            pose.localRotations[static_cast<size_t>(clav)],
            glm::radians(s * elev * 0.35f), glm::vec3(0.0f, 0.0f, 1.0f));
        pose.localRotations[static_cast<size_t>(clav)] = rotationAbout(
            pose.localRotations[static_cast<size_t>(clav)],
            glm::radians(s * protract * 0.30f), glm::vec3(0.0f, 1.0f, 0.0f));
        pose.localRotations[static_cast<size_t>(scap)] = rotationAbout(
            pose.localRotations[static_cast<size_t>(scap)],
            glm::radians(s * (elev * 0.65f + upward)),
            glm::vec3(0.0f, 0.0f, 1.0f));
        pose.localRotations[static_cast<size_t>(scap)] = rotationAbout(
            pose.localRotations[static_cast<size_t>(scap)],
            glm::radians(s * protract * 0.70f),
            glm::vec3(0.0f, 1.0f, 0.0f));
        // Glenohumeral ball-and-socket motion.
        glm::quat gleno(1.0f, 0.0f, 0.0f, 0.0f);
        gleno = rotationAbout(gleno, glm::radians(-flex),
                              glm::vec3(1.0f, 0.0f, 0.0f));
        gleno = rotationAbout(gleno, glm::radians(s * abd),
                              glm::vec3(0.0f, 0.0f, 1.0f));
        gleno = rotationAbout(gleno, glm::radians(s * internal),
                              glm::vec3(0.0f, 1.0f, 0.0f));
        // Preserve any explicit base shoulder rotation by composing the
        // requested glenohumeral motion on top of it.
        pose.localRotations[static_cast<size_t>(shoulder)] =
            glm::normalize(gleno *
                pose.localRotations[static_cast<size_t>(shoulder)]);
    }
    skeleton.clampPose(pose);
    alignGlenohumeralJoint(skeleton, profile, pose, left, right);
    return pose;
}
