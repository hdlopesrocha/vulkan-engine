#include "src/core/character/CharacterUpperLimbArticulation.hpp"

#include <algorithm>
#include <cmath>

#include <glm/gtc/constants.hpp>
#include <glm/gtx/quaternion.hpp>

namespace {

glm::quat composeLocal(const glm::quat& base, float angleRadians,
                       const glm::vec3& axis) {
    if (std::abs(angleRadians) < 1.0e-9f) return glm::normalize(base);
    return glm::normalize(glm::angleAxis(angleRadians, axis) * base);
}

float clampDeg(float value, float lo, float hi) {
    if (!std::isfinite(value)) return 0.0f;
    return std::clamp(value, lo, hi);
}

}  // namespace

SkeletonPose CharacterUpperLimbArticulation::apply(
    const CharacterSkeleton& skeleton,
    const CharacterAnatomyProfile& profile,
    const SkeletonPose& basePose, const UpperLimbMotion& motion,
    bool left, bool right) {
    (void)profile;
    SkeletonPose pose = basePose;
    const float elbowDeg = clampDeg(motion.elbowFlexionDeg, -140.0f, 140.0f);
    const float pronationDeg = clampDeg(motion.forearmPronationDeg, -85.0f,
                                        85.0f);
    const float wristFlexDeg = clampDeg(motion.wristFlexionDeg, -70.0f, 70.0f);
    const float wristDevDeg = clampDeg(motion.wristRadialDeviationDeg,
                                       -35.0f, 35.0f);
    const float opposeDeg = clampDeg(motion.thumbOppositionDeg -
                                         motion.thumbRepositionDeg,
                                     -80.0f, 80.0f);

    const CharacterBoneId thumbProxL = CharacterBoneId::LeftThumbProximal;
    const CharacterBoneId thumbDistL = CharacterBoneId::LeftThumbDistal;
    const CharacterBoneId thumbProxR = CharacterBoneId::RightThumbProximal;
    const CharacterBoneId thumbDistR = CharacterBoneId::RightThumbDistal;
    const CharacterBoneId indexProxL = CharacterBoneId::LeftIndexProximal;
    const CharacterBoneId indexMidL = CharacterBoneId::LeftIndexMiddle;
    const CharacterBoneId indexDistL = CharacterBoneId::LeftIndexDistal;
    const CharacterBoneId middleProxL = CharacterBoneId::LeftMiddleProximal;
    const CharacterBoneId middleMidL = CharacterBoneId::LeftMiddleMiddle;
    const CharacterBoneId middleDistL = CharacterBoneId::LeftMiddleDistal;
    const CharacterBoneId ringProxL = CharacterBoneId::LeftRingProximal;
    const CharacterBoneId ringMidL = CharacterBoneId::LeftRingMiddle;
    const CharacterBoneId ringDistL = CharacterBoneId::LeftRingDistal;
    const CharacterBoneId littleProxL = CharacterBoneId::LeftLittleProximal;
    const CharacterBoneId littleMidL = CharacterBoneId::LeftLittleMiddle;
    const CharacterBoneId littleDistL = CharacterBoneId::LeftLittleDistal;
    const CharacterBoneId indexProxR = CharacterBoneId::RightIndexProximal;
    const CharacterBoneId indexMidR = CharacterBoneId::RightIndexMiddle;
    const CharacterBoneId indexDistR = CharacterBoneId::RightIndexDistal;
    const CharacterBoneId middleProxR = CharacterBoneId::RightMiddleProximal;
    const CharacterBoneId middleMidR = CharacterBoneId::RightMiddleMiddle;
    const CharacterBoneId middleDistR = CharacterBoneId::RightMiddleDistal;
    const CharacterBoneId ringProxR = CharacterBoneId::RightRingProximal;
    const CharacterBoneId ringMidR = CharacterBoneId::RightRingMiddle;
    const CharacterBoneId ringDistR = CharacterBoneId::RightRingDistal;
    const CharacterBoneId littleProxR = CharacterBoneId::RightLittleProximal;
    const CharacterBoneId littleMidR = CharacterBoneId::RightLittleMiddle;
    const CharacterBoneId littleDistR = CharacterBoneId::RightLittleDistal;

    // Spread signs: index abducts laterally (+X left), ring/little medially.
    const float spreadSign[5] = {0.0f, 1.0f, 0.0f, -1.0f, -1.0f};

    for (int si = 0; si < 2; ++si) {
        const bool isLeft = si == 0;
        if ((isLeft && !left) || (!isLeft && !right)) continue;
        const float sx = isLeft ? 1.0f : -1.0f;
        const CharacterBoneId elbow = isLeft ? CharacterBoneId::LeftElbow
                                             : CharacterBoneId::RightElbow;
        const CharacterBoneId wrist = isLeft ? CharacterBoneId::LeftWrist
                                             : CharacterBoneId::RightWrist;
        const CharacterBoneId radius = isLeft ? CharacterBoneId::LeftRadius
                                              : CharacterBoneId::RightRadius;
        const CharacterBoneId ulna = isLeft ? CharacterBoneId::LeftUlna
                                            : CharacterBoneId::RightUlna;
        // Elbow flexion/extension around the hinge axis (same local X for
        // both sides, negative = flexion in this rig).
        pose.localRotations[static_cast<size_t>(elbow)] = composeLocal(
            pose.localRotations[static_cast<size_t>(elbow)],
            glm::radians(-elbowDeg), glm::vec3(1.0f, 0.0f, 0.0f));

        // Forearm pronation/supination: hand/wrist axial twist plus radius
        // and ulna axial follow-through (documented rigid approximation).
        glm::quat& wristQ = pose.localRotations[static_cast<size_t>(wrist)];
        wristQ = composeLocal(wristQ, glm::radians(-wristFlexDeg),
                              glm::vec3(1.0f, 0.0f, 0.0f));
        const float devRad = glm::radians(sx * wristDevDeg);
        wristQ = composeLocal(wristQ, devRad, glm::vec3(0.0f, 0.0f, 1.0f));
        wristQ = composeLocal(wristQ, glm::radians(sx * pronationDeg),
                              glm::vec3(0.0f, 1.0f, 0.0f));
        pose.localRotations[static_cast<size_t>(radius)] = composeLocal(
            pose.localRotations[static_cast<size_t>(radius)],
            glm::radians(sx * pronationDeg * 0.55f),
            glm::vec3(0.0f, 1.0f, 0.0f));
        pose.localRotations[static_cast<size_t>(ulna)] = composeLocal(
            pose.localRotations[static_cast<size_t>(ulna)],
            glm::radians(sx * pronationDeg * 0.30f),
            glm::vec3(0.0f, 1.0f, 0.0f));

        const CharacterBoneId thumbProx = isLeft ? thumbProxL : thumbProxR;
        const CharacterBoneId thumbDist = isLeft ? thumbDistL : thumbDistR;
        const CharacterBoneId px[5] = {
            thumbProx,
            isLeft ? indexProxL : indexProxR,
            isLeft ? middleProxL : middleProxR,
            isLeft ? ringProxL : ringProxR,
            isLeft ? littleProxL : littleProxR};
        const CharacterBoneId mx[5] = {
            thumbDist,
            isLeft ? indexMidL : indexMidR,
            isLeft ? middleMidL : middleMidR,
            isLeft ? ringMidL : ringMidR,
            isLeft ? littleMidL : littleMidR};
        const CharacterBoneId dx[5] = {
            thumbDist,
            isLeft ? indexDistL : indexDistR,
            isLeft ? middleDistL : middleDistR,
            isLeft ? ringDistL : ringDistR,
            isLeft ? littleDistL : littleDistR};
        for (size_t d = 0; d < 5; ++d) {
            const float flex = clampDeg(motion.fingerFlexionDeg[d], -20.0f,
                                        100.0f);
            const float abd = clampDeg(motion.fingerAbductionDeg[d],
                                       -25.0f, 25.0f);
            if (d == 0) {
                const float thumbFlex = flex * 0.55f;
                glm::quat& q = pose.localRotations[
                    static_cast<size_t>(thumbProx)];
                q = composeLocal(q, glm::radians(-sx * opposeDeg * 0.55f),
                                 glm::vec3(0.0f, 0.0f, 1.0f));
                q = composeLocal(q, glm::radians(-opposeDeg * 0.35f),
                                 glm::vec3(1.0f, 0.0f, 0.0f));
                q = composeLocal(q, glm::radians(-thumbFlex),
                                 glm::vec3(1.0f, 0.0f, 0.0f));
                pose.localRotations[static_cast<size_t>(thumbDist)] =
                    composeLocal(
                        pose.localRotations[static_cast<size_t>(thumbDist)],
                        glm::radians(-flex * 0.65f),
                        glm::vec3(1.0f, 0.0f, 0.0f));
            } else {
                const float sign = sx * spreadSign[d];
                glm::quat& q = pose.localRotations[static_cast<size_t>(px[d])];
                q = composeLocal(q, glm::radians(-flex * 0.9f),
                                 glm::vec3(1.0f, 0.0f, 0.0f));
                q = composeLocal(q, glm::radians(sign * abd),
                                 glm::vec3(0.0f, 0.0f, 1.0f));
                pose.localRotations[static_cast<size_t>(mx[d])] = composeLocal(
                    pose.localRotations[static_cast<size_t>(mx[d])],
                    glm::radians(-flex * 0.85f), glm::vec3(1.0f, 0.0f, 0.0f));
                pose.localRotations[static_cast<size_t>(dx[d])] = composeLocal(
                    pose.localRotations[static_cast<size_t>(dx[d])],
                    glm::radians(-flex * 0.65f), glm::vec3(1.0f, 0.0f, 0.0f));
            }
        }
    }
    skeleton.clampPose(pose);
    return pose;
}

SkeletonPose CharacterUpperLimbArticulation::applyWithShoulder(
    const CharacterSkeleton& skeleton,
    const CharacterAnatomyProfile& profile,
    const SkeletonPose& basePose,
    const ShoulderGirdleMotion& shoulderMotion, const UpperLimbMotion& motion,
    bool left, bool right) {
    const SkeletonPose shoulderPose = CharacterShoulderGirdleArticulation::apply(
        skeleton, profile, basePose, shoulderMotion, left, right);
    return apply(skeleton, profile, shoulderPose, motion, left, right);
}
