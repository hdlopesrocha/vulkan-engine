#include "src/core/character/PosePresetCatalogue.hpp"

#include <algorithm>
#include <cmath>

#include <glm/gtc/quaternion.hpp>

#include "src/core/character/CharacterBoneId.hpp"

namespace {

glm::quat rx(float degrees) {
    return glm::angleAxis(glm::radians(degrees), glm::vec3(1.0f, 0.0f, 0.0f));
}

glm::quat ry(float degrees) {
    return glm::angleAxis(glm::radians(degrees), glm::vec3(0.0f, 1.0f, 0.0f));
}

glm::quat rz(float degrees) {
    return glm::angleAxis(glm::radians(degrees), glm::vec3(0.0f, 0.0f, 1.0f));
}

void setRot(SkeletonPose& pose, CharacterBoneId bone, const glm::quat& q) {
    pose.localRotations[static_cast<size_t>(bone)] = glm::normalize(q);
}

void setOffset(SkeletonPose& pose, CharacterBoneId bone,
               const glm::vec3& offset) {
    pose.localOffsets[static_cast<size_t>(bone)] = offset;
}

void curlFingers(SkeletonPose& pose, bool left) {
    struct FingerBones {
        CharacterBoneId thumbP, thumbD;
        CharacterBoneId indexP, indexM, indexD;
        CharacterBoneId middleP, middleM, middleD;
        CharacterBoneId ringP, ringM, ringD;
        CharacterBoneId littleP, littleM, littleD;
    };
    FingerBones bones;
    if (left) {
        bones = {CharacterBoneId::LeftThumbProximal,
                 CharacterBoneId::LeftThumbDistal,
                 CharacterBoneId::LeftIndexProximal,
                 CharacterBoneId::LeftIndexMiddle,
                 CharacterBoneId::LeftIndexDistal,
                 CharacterBoneId::LeftMiddleProximal,
                 CharacterBoneId::LeftMiddleMiddle,
                 CharacterBoneId::LeftMiddleDistal,
                 CharacterBoneId::LeftRingProximal,
                 CharacterBoneId::LeftRingMiddle,
                 CharacterBoneId::LeftRingDistal,
                 CharacterBoneId::LeftLittleProximal,
                 CharacterBoneId::LeftLittleMiddle,
                 CharacterBoneId::LeftLittleDistal};
    } else {
        bones = {CharacterBoneId::RightThumbProximal,
                 CharacterBoneId::RightThumbDistal,
                 CharacterBoneId::RightIndexProximal,
                 CharacterBoneId::RightIndexMiddle,
                 CharacterBoneId::RightIndexDistal,
                 CharacterBoneId::RightMiddleProximal,
                 CharacterBoneId::RightMiddleMiddle,
                 CharacterBoneId::RightMiddleDistal,
                 CharacterBoneId::RightRingProximal,
                 CharacterBoneId::RightRingMiddle,
                 CharacterBoneId::RightRingDistal,
                 CharacterBoneId::RightLittleProximal,
                 CharacterBoneId::RightLittleMiddle,
                 CharacterBoneId::RightLittleDistal};
    }
    // Curl toward palm (+Z): negative X rotation.
    setRot(pose, bones.thumbP, rx(-18.0f) * rz(left ? 12.0f : -12.0f));
    setRot(pose, bones.thumbD, rx(-12.0f));
    for (CharacterBoneId b : {bones.indexP, bones.indexM, bones.indexD}) {
        setRot(pose, b, rx(-14.0f));
    }
    for (CharacterBoneId b : {bones.middleP, bones.middleM, bones.middleD}) {
        setRot(pose, b, rx(-18.0f));
    }
    for (CharacterBoneId b : {bones.ringP, bones.ringM, bones.ringD}) {
        setRot(pose, b, rx(-20.0f));
    }
    for (CharacterBoneId b : {bones.littleP, bones.littleM, bones.littleD}) {
        setRot(pose, b, rx(-22.0f));
    }
}

void neutralPose(SkeletonPose& pose) {
    pose = SkeletonPose{};
    setRot(pose, CharacterBoneId::LeftShoulder, rz(4.0f));
    setRot(pose, CharacterBoneId::RightShoulder, rz(-4.0f));
    setRot(pose, CharacterBoneId::LeftElbow, rx(-10.0f));
    setRot(pose, CharacterBoneId::RightElbow, rx(-10.0f));
    curlFingers(pose, true);
    curlFingers(pose, false);
}

}  // namespace

void PosePresetCatalogue::apply(PosePreset preset, SkeletonPose& pose,
                                HandParameters* leftHand,
                                HandParameters* rightHand,
                                FacialParameters* face) {
    neutralPose(pose);
    if (face) face->resetExpressions();
    switch (preset) {
        case PosePreset::Neutral:
            if (leftHand) leftHand->setGesture(HandGesture::Relaxed);
            if (rightHand) rightHand->setGesture(HandGesture::Relaxed);
            break;
        case PosePreset::ArmsRaised:
            // Flex shoulders forward/up and abduct slightly.
            setRot(pose, CharacterBoneId::LeftShoulder,
                   rz(-55.0f) * rx(-75.0f));
            setRot(pose, CharacterBoneId::RightShoulder,
                   rz(55.0f) * rx(-75.0f));
            setRot(pose, CharacterBoneId::LeftElbow, rx(-25.0f));
            setRot(pose, CharacterBoneId::RightElbow, rx(-25.0f));
            if (leftHand) leftHand->setGesture(HandGesture::Open);
            if (rightHand) rightHand->setGesture(HandGesture::Open);
            break;
        case PosePreset::ElbowFlexion:
            setRot(pose, CharacterBoneId::LeftShoulder, rx(-25.0f));
            setRot(pose, CharacterBoneId::RightShoulder, rx(-25.0f));
            setRot(pose, CharacterBoneId::LeftElbow, rx(-115.0f));
            setRot(pose, CharacterBoneId::RightElbow, rx(-115.0f));
            if (leftHand) leftHand->setGesture(HandGesture::Fist);
            if (rightHand) rightHand->setGesture(HandGesture::Fist);
            break;
        case PosePreset::ClosedFist:
            if (leftHand) leftHand->setGesture(HandGesture::Fist);
            if (rightHand) rightHand->setGesture(HandGesture::Fist);
            break;
        case PosePreset::OpenHand:
            if (leftHand) leftHand->setGesture(HandGesture::Open);
            if (rightHand) rightHand->setGesture(HandGesture::Open);
            break;
        case PosePreset::Squatting:
            setOffset(pose, CharacterBoneId::Pelvis, {0.0f, -0.22f, -0.04f});
            setRot(pose, CharacterBoneId::Pelvis, rx(-12.0f));
            setRot(pose, CharacterBoneId::Spine, rx(18.0f));
            setRot(pose, CharacterBoneId::Chest, rx(8.0f));
            setRot(pose, CharacterBoneId::LeftHip, rx(-72.0f));
            setRot(pose, CharacterBoneId::RightHip, rx(-72.0f));
            setRot(pose, CharacterBoneId::LeftKnee, rx(105.0f));
            setRot(pose, CharacterBoneId::RightKnee, rx(105.0f));
            setRot(pose, CharacterBoneId::LeftAnkle, rx(20.0f));
            setRot(pose, CharacterBoneId::RightAnkle, rx(20.0f));
            setRot(pose, CharacterBoneId::LeftShoulder, rx(-45.0f));
            setRot(pose, CharacterBoneId::RightShoulder, rx(-45.0f));
            setRot(pose, CharacterBoneId::LeftElbow, rx(-55.0f));
            setRot(pose, CharacterBoneId::RightElbow, rx(-55.0f));
            break;
        case PosePreset::Sitting:
            setOffset(pose, CharacterBoneId::Pelvis, {0.0f, -0.24f, 0.0f});
            setRot(pose, CharacterBoneId::LeftHip, rx(-88.0f));
            setRot(pose, CharacterBoneId::RightHip, rx(-88.0f));
            setRot(pose, CharacterBoneId::LeftKnee, rx(90.0f));
            setRot(pose, CharacterBoneId::RightKnee, rx(90.0f));
            setRot(pose, CharacterBoneId::LeftShoulder, rx(-20.0f));
            setRot(pose, CharacterBoneId::RightShoulder, rx(-20.0f));
            setRot(pose, CharacterBoneId::LeftElbow, rx(-50.0f));
            setRot(pose, CharacterBoneId::RightElbow, rx(-50.0f));
            if (leftHand) leftHand->setGesture(HandGesture::Relaxed);
            if (rightHand) rightHand->setGesture(HandGesture::Relaxed);
            break;
        case PosePreset::ForwardBending:
            setRot(pose, CharacterBoneId::Pelvis, rx(18.0f));
            setRot(pose, CharacterBoneId::Spine, rx(28.0f));
            setRot(pose, CharacterBoneId::Lumbar1, rx(10.0f));
            setRot(pose, CharacterBoneId::Lumbar2, rx(10.0f));
            setRot(pose, CharacterBoneId::Lumbar3, rx(10.0f));
            setRot(pose, CharacterBoneId::Chest, rx(18.0f));
            setRot(pose, CharacterBoneId::Neck, rx(-12.0f));
            setRot(pose, CharacterBoneId::Head, rx(-10.0f));
            setRot(pose, CharacterBoneId::LeftKnee, rx(12.0f));
            setRot(pose, CharacterBoneId::RightKnee, rx(12.0f));
            break;
        case PosePreset::HeadRotation:
            setRot(pose, CharacterBoneId::Neck, ry(32.0f) * rx(4.0f));
            setRot(pose, CharacterBoneId::Head, ry(28.0f) * rz(4.0f));
            setRot(pose, CharacterBoneId::Cervical1, ry(8.0f));
            setRot(pose, CharacterBoneId::Cervical2, ry(8.0f));
            setRot(pose, CharacterBoneId::Cervical3, ry(8.0f));
            break;
        case PosePreset::Smile:
        case PosePreset::Frown:
        case PosePreset::Surprise:
        case PosePreset::Angry:
        case PosePreset::Sadness: {
            const FacialExpression expression =
                preset == PosePreset::Smile ? FacialExpression::Smile
                : preset == PosePreset::Frown ? FacialExpression::Frown
                : preset == PosePreset::Surprise ? FacialExpression::Surprise
                : preset == PosePreset::Angry ? FacialExpression::Anger
                                              : FacialExpression::Sadness;
            if (face) face->setExpression(expression, 1.0f);
            break;
        }
        case PosePreset::Count:
            break;
    }
}
