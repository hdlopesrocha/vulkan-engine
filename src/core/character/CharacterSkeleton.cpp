#include "src/core/character/CharacterSkeleton.hpp"

#include <cmath>

CharacterSkeleton::CharacterSkeleton() {
    JointConstraint rootJoint;
    rootJoint.type = JointType::BallAndSocket;
    addBone(CharacterBoneId::Root, -1, glm::vec3(0.0f, 0.0f, 0.0f), rootJoint);

    JointConstraint pelvisJoint;
    pelvisJoint.type = JointType::Gliding;
    pelvisJoint.constrained = true;
    pelvisJoint.limitMinDeg = glm::vec3(-8.0f, -20.0f, -8.0f);
    pelvisJoint.limitMaxDeg = glm::vec3(8.0f, 20.0f, 8.0f);
    pelvisJoint.stiffness = 1.0f;
    pelvisJoint.damping = 0.2f;
    addBone(CharacterBoneId::Pelvis,
            indexOf(CharacterBoneId::Root),
            glm::vec3(0.0f, 0.97f, 0.0f), pelvisJoint);

    JointConstraint spineJoint;
    spineJoint.type = JointType::Vertebral;
    spineJoint.constrained = true;
    spineJoint.limitMinDeg = glm::vec3(-25.0f, -25.0f, -20.0f);
    spineJoint.limitMaxDeg = glm::vec3(30.0f, 25.0f, 20.0f);
    spineJoint.stiffness = 1.2f;
    spineJoint.damping = 0.25f;
    addBone(CharacterBoneId::Spine, indexOf(CharacterBoneId::Pelvis),
            glm::vec3(0.0f, 0.12f, 0.0f), spineJoint);

    JointConstraint chestJoint = spineJoint;
    chestJoint.limitMinDeg = glm::vec3(-20.0f, -30.0f, -18.0f);
    chestJoint.limitMaxDeg = glm::vec3(25.0f, 30.0f, 18.0f);
    addBone(CharacterBoneId::Chest, indexOf(CharacterBoneId::Spine),
            glm::vec3(0.0f, 0.20f, 0.0f), chestJoint);

    JointConstraint neckJoint;
    neckJoint.type = JointType::Condyloid;
    neckJoint.constrained = true;
    neckJoint.limitMinDeg = glm::vec3(-35.0f, -50.0f, -30.0f);
    neckJoint.limitMaxDeg = glm::vec3(35.0f, 50.0f, 30.0f);
    neckJoint.stiffness = 1.6f;
    neckJoint.damping = 0.35f;
    addBone(CharacterBoneId::Neck, indexOf(CharacterBoneId::Chest),
            glm::vec3(0.0f, 0.26f, 0.0f), neckJoint);
    addBone(CharacterBoneId::Head, indexOf(CharacterBoneId::Neck),
            glm::vec3(0.0f, 0.09f, 0.0f), neckJoint);

    JointConstraint shoulderJoint;
    shoulderJoint.type = JointType::BallAndSocket;
    shoulderJoint.constrained = true;
    shoulderJoint.limitMinDeg = glm::vec3(-120.0f, -70.0f, -80.0f);
    shoulderJoint.limitMaxDeg = glm::vec3(70.0f, 70.0f, 80.0f);
    shoulderJoint.stiffness = 0.80f;
    shoulderJoint.damping = 0.20f;
    JointConstraint elbowJoint;
    elbowJoint.type = JointType::Hinge;
    elbowJoint.constrained = true;
    elbowJoint.limitMinDeg = glm::vec3(-150.0f, 0.0f, 0.0f);
    elbowJoint.limitMaxDeg = glm::vec3(0.0f, 0.0f, 0.0f);
    elbowJoint.stiffness = 0.90f;
    elbowJoint.damping = 0.15f;
    JointConstraint wristJoint;
    wristJoint.type = JointType::Condyloid;
    wristJoint.constrained = true;
    wristJoint.limitMinDeg = glm::vec3(-60.0f, -45.0f, -35.0f);
    wristJoint.limitMaxDeg = glm::vec3(60.0f, 45.0f, 35.0f);
    wristJoint.stiffness = 0.75f;
    wristJoint.damping = 0.15f;

    addBone(CharacterBoneId::LeftShoulder, indexOf(CharacterBoneId::Chest),
            glm::vec3(0.205f, 0.19f, 0.0f), shoulderJoint);
    addBone(CharacterBoneId::LeftElbow, indexOf(CharacterBoneId::LeftShoulder),
            glm::vec3(0.0f, -0.27f, 0.0f), elbowJoint);
    addBone(CharacterBoneId::LeftWrist, indexOf(CharacterBoneId::LeftElbow),
            glm::vec3(0.0f, -0.24f, 0.0f), wristJoint);
    addBone(CharacterBoneId::RightShoulder, indexOf(CharacterBoneId::Chest),
            glm::vec3(-0.205f, 0.19f, 0.0f), shoulderJoint);
    addBone(CharacterBoneId::RightElbow, indexOf(CharacterBoneId::RightShoulder),
            glm::vec3(0.0f, -0.27f, 0.0f), elbowJoint);
    addBone(CharacterBoneId::RightWrist, indexOf(CharacterBoneId::RightElbow),
            glm::vec3(0.0f, -0.24f, 0.0f), wristJoint);

    JointConstraint hipJoint;
    hipJoint.type = JointType::BallAndSocket;
    hipJoint.constrained = true;
    hipJoint.limitMinDeg = glm::vec3(-80.0f, -45.0f, -35.0f);
    hipJoint.limitMaxDeg = glm::vec3(40.0f, 45.0f, 35.0f);
    hipJoint.stiffness = 1.15f;
    hipJoint.damping = 0.20f;
    JointConstraint kneeJoint;
    kneeJoint.type = JointType::Hinge;
    kneeJoint.constrained = true;
    kneeJoint.limitMinDeg = glm::vec3(0.0f, 0.0f, 0.0f);
    kneeJoint.limitMaxDeg = glm::vec3(150.0f, 0.0f, 0.0f);
    kneeJoint.stiffness = 1.20f;
    kneeJoint.damping = 0.20f;
    JointConstraint ankleJoint;
    ankleJoint.type = JointType::Condyloid;
    ankleJoint.constrained = true;
    ankleJoint.limitMinDeg = glm::vec3(-50.0f, -30.0f, -25.0f);
    ankleJoint.limitMaxDeg = glm::vec3(40.0f, 30.0f, 25.0f);
    ankleJoint.stiffness = 1.00f;
    ankleJoint.damping = 0.15f;

    addBone(CharacterBoneId::LeftHip, indexOf(CharacterBoneId::Pelvis),
            glm::vec3(0.09f, -0.02f, 0.0f), hipJoint);
    addBone(CharacterBoneId::LeftKnee, indexOf(CharacterBoneId::LeftHip),
            glm::vec3(0.0f, -0.45f, 0.0f), kneeJoint);
    addBone(CharacterBoneId::LeftAnkle, indexOf(CharacterBoneId::LeftKnee),
            glm::vec3(0.0f, -0.42f, 0.0f), ankleJoint);
    addBone(CharacterBoneId::RightHip, indexOf(CharacterBoneId::Pelvis),
            glm::vec3(-0.09f, -0.02f, 0.0f), hipJoint);
    addBone(CharacterBoneId::RightKnee, indexOf(CharacterBoneId::RightHip),
            glm::vec3(0.0f, -0.45f, 0.0f), kneeJoint);
    addBone(CharacterBoneId::RightAnkle, indexOf(CharacterBoneId::RightKnee),
            glm::vec3(0.0f, -0.42f, 0.0f), ankleJoint);
}

void CharacterSkeleton::addBone(CharacterBoneId id, int parent,
                                const glm::vec3& restLocalTranslation,
                                const JointConstraint& joint) {
    SkeletonBone bone;
    bone.id = id;
    bone.parent = parent;
    bone.restLocalTranslation = restLocalTranslation;
    bone.joint = joint;
    bone.joint.sanitize();
    bones_.push_back(bone);
}

const SkeletonBone* CharacterSkeleton::bone(CharacterBoneId id) const {
    const int index = indexOf(id);
    return index >= 0 ? &bones_[static_cast<size_t>(index)] : nullptr;
}

const SkeletonBone& CharacterSkeleton::boneAt(size_t index) const {
    return bones_[index];
}

int CharacterSkeleton::indexOf(CharacterBoneId id) const {
    for (size_t i = 0; i < bones_.size(); ++i) {
        if (bones_[i].id == id) return static_cast<int>(i);
    }
    return -1;
}

void CharacterSkeleton::clampPose(SkeletonPose& pose) const {
    for (const SkeletonBone& boneDef : bones_) {
        const size_t index = static_cast<size_t>(boneDef.id);
        if (index >= kCharacterBoneCount) continue;
        pose.localRotations[index] =
            boneDef.joint.clampRotation(pose.localRotations[index]);
    }
}

std::array<glm::mat4, kCharacterBoneCount>
CharacterSkeleton::evaluateWorld(const SkeletonPose& inputPose) const {
    SkeletonPose pose = inputPose;
    clampPose(pose);
    std::array<glm::mat4, kCharacterBoneCount> world{};
    for (size_t i = 0; i < kCharacterBoneCount; ++i) world[i] = glm::mat4(1.0f);
    for (const SkeletonBone& boneDef : bones_) {
        const size_t index = static_cast<size_t>(boneDef.id);
        if (index >= kCharacterBoneCount) continue;
        glm::mat4 local;
        if (boneDef.id == CharacterBoneId::Root) {
            local = glm::translate(glm::mat4(1.0f), pose.rootPosition) *
                    glm::mat4_cast(glm::normalize(pose.rootRotation));
        } else {
            local = glm::translate(glm::mat4(1.0f),
                                   boneDef.restLocalTranslation +
                                       pose.localOffsets[index]) *
                    glm::mat4_cast(glm::normalize(pose.localRotations[index]));
        }
        if (boneDef.parent >= 0 &&
            static_cast<size_t>(boneDef.parent) < kCharacterBoneCount) {
            world[index] = world[static_cast<size_t>(boneDef.parent)] * local;
        } else {
            world[index] = local;
        }
    }
    return world;
}

std::array<glm::quat, kCharacterBoneCount>
CharacterSkeleton::evaluateWorldRotations(const SkeletonPose& pose) const {
    const auto world = evaluateWorld(pose);
    std::array<glm::quat, kCharacterBoneCount> rotations{};
    for (size_t i = 0; i < kCharacterBoneCount; ++i) {
        glm::mat3 rotation(world[i]);
        for (int c = 0; c < 3; ++c) {
            const float len = glm::length(rotation[c]);
            if (len > 1.0e-8f) rotation[c] /= len;
        }
        rotations[i] = glm::normalize(glm::quat_cast(rotation));
    }
    return rotations;
}

glm::vec3 CharacterSkeleton::boneWorldPosition(
    const std::array<glm::mat4, kCharacterBoneCount>& world,
    CharacterBoneId id) const {
    const size_t index = static_cast<size_t>(id);
    if (index >= kCharacterBoneCount) return glm::vec3(0.0f);
    return glm::vec3(world[index][3]);
}
