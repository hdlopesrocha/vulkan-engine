#include "src/core/character/CharacterLowerLimbArticulation.hpp"

#include <algorithm>
#include <cmath>

#include <glm/gtc/constants.hpp>
#include <glm/gtx/quaternion.hpp>

#include "src/core/character/CharacterBoneId.hpp"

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

SkeletonPose CharacterLowerLimbArticulation::apply(
    const CharacterSkeleton& skeleton, const CharacterAnatomyProfile& profile,
    const SkeletonPose& basePose, const LowerLimbMotion& motion,
    bool left, bool right) {
    (void)skeleton;
    (void)profile;
    SkeletonPose pose = basePose;
    const float hipFlex = clampDeg(motion.hipFlexionDeg, -35.0f, 125.0f);
    const float hipAbd = clampDeg(motion.hipAbductionDeg, -25.0f, 55.0f);
    const float hipRot = clampDeg(motion.hipRotationDeg, -50.0f, 50.0f);
    const float kneeFlex = clampDeg(motion.kneeFlexionDeg, -5.0f, 145.0f);
    const float tibRot = clampDeg(motion.tibialRotationDeg, -8.0f, 8.0f);
    const float ankleDorsi = clampDeg(motion.ankleDorsiflexionDeg, -55.0f,
                                      28.0f);
    const float footInv = clampDeg(motion.footInversionDeg, -25.0f, 35.0f);
    const float footAbd = clampDeg(motion.footAbductionDeg, -25.0f, 25.0f);
    const float halluxFlex = clampDeg(motion.halluxFlexionDeg, -35.0f, 60.0f);
    const float halluxAbd = clampDeg(motion.halluxAbductionDeg, -12.0f, 12.0f);

    for (int si = 0; si < 2; ++si) {
        const bool isLeft = si == 0;
        if ((isLeft && !left) || (!isLeft && !right)) continue;
        const float sx = isLeft ? 1.0f : -1.0f;
        const CharacterBoneId hip = isLeft ? CharacterBoneId::LeftHip
                                           : CharacterBoneId::RightHip;
        const CharacterBoneId knee = isLeft ? CharacterBoneId::LeftKnee
                                            : CharacterBoneId::RightKnee;
        const CharacterBoneId ankle = isLeft ? CharacterBoneId::LeftAnkle
                                             : CharacterBoneId::RightAnkle;
        const CharacterBoneId tibia = isLeft ? CharacterBoneId::LeftTibia
                                             : CharacterBoneId::RightTibia;
        const CharacterBoneId tarsals = isLeft ? CharacterBoneId::LeftTarsals
                                               : CharacterBoneId::RightTarsals;
        glm::quat& hipQ = pose.localRotations[static_cast<size_t>(hip)];
        // Positive flexion moves the thigh anteriorly (+Z).
        hipQ = composeLocal(hipQ, glm::radians(-hipFlex), glm::vec3(1, 0, 0));
        // Positive abduction moves each thigh laterally.
        hipQ = composeLocal(hipQ, glm::radians(sx * hipAbd), glm::vec3(0, 0, 1));
        // Positive internal rotation twists the leg inward.
        hipQ = composeLocal(hipQ, glm::radians(-sx * hipRot), glm::vec3(0, 1, 0));

        glm::quat& kneeQ = pose.localRotations[static_cast<size_t>(knee)];
        // Flexion bends the shank posteriorly relative to the thigh.
        kneeQ = composeLocal(kneeQ, glm::radians(kneeFlex), glm::vec3(1, 0, 0));
        // Bounded tibial/fibular axial rotation is approximated on the tibia
        // and ankle frames (the existing knee joint permits only X rotation).
        glm::quat& tibQ = pose.localRotations[static_cast<size_t>(tibia)];
        tibQ = composeLocal(tibQ, glm::radians(sx * tibRot),
                            glm::vec3(0, 1, 0));

        glm::quat& ankleQ = pose.localRotations[static_cast<size_t>(ankle)];
        // Positive dorsiflexion lifts the toes (negative X rotation).
        ankleQ = composeLocal(ankleQ, glm::radians(-ankleDorsi),
                              glm::vec3(1, 0, 0));
        ankleQ = composeLocal(ankleQ, glm::radians(sx * tibRot),
                              glm::vec3(0, 1, 0));

        glm::quat& footQ = pose.localRotations[static_cast<size_t>(tarsals)];
        // Inversion raises the medial border; abduction swings the forefoot
        // laterally around the vertical axis.
        footQ = composeLocal(footQ, glm::radians(-sx * footInv),
                             glm::vec3(0, 0, 1));
        footQ = composeLocal(footQ, glm::radians(sx * footAbd),
                             glm::vec3(0, 1, 0));

        const CharacterBoneId prox[5] = {
            isLeft ? CharacterBoneId::LeftHalluxProximal : CharacterBoneId::RightHalluxProximal,
            isLeft ? CharacterBoneId::LeftToe2Proximal : CharacterBoneId::RightToe2Proximal,
            isLeft ? CharacterBoneId::LeftToe3Proximal : CharacterBoneId::RightToe3Proximal,
            isLeft ? CharacterBoneId::LeftToe4Proximal : CharacterBoneId::RightToe4Proximal,
            isLeft ? CharacterBoneId::LeftToe5Proximal : CharacterBoneId::RightToe5Proximal};
        const CharacterBoneId mid[5] = {
            CharacterBoneId::Root,
            isLeft ? CharacterBoneId::LeftToe2Middle : CharacterBoneId::RightToe2Middle,
            isLeft ? CharacterBoneId::LeftToe3Middle : CharacterBoneId::RightToe3Middle,
            isLeft ? CharacterBoneId::LeftToe4Middle : CharacterBoneId::RightToe4Middle,
            isLeft ? CharacterBoneId::LeftToe5Middle : CharacterBoneId::RightToe5Middle};
        const CharacterBoneId dist[5] = {
            isLeft ? CharacterBoneId::LeftHalluxDistal : CharacterBoneId::RightHalluxDistal,
            isLeft ? CharacterBoneId::LeftToe2Distal : CharacterBoneId::RightToe2Distal,
            isLeft ? CharacterBoneId::LeftToe3Distal : CharacterBoneId::RightToe3Distal,
            isLeft ? CharacterBoneId::LeftToe4Distal : CharacterBoneId::RightToe4Distal,
            isLeft ? CharacterBoneId::LeftToe5Distal : CharacterBoneId::RightToe5Distal};
        const float spreadSign[5] = {0.0f, 1.0f, 0.0f, -1.0f, -1.0f};
        for (size_t d = 0; d < 5; ++d) {
            float flex = clampDeg(motion.toeFlexionDeg[d], -35.0f, 70.0f);
            if (d == 0 && halluxFlex != 0.0f) flex = halluxFlex;
            const float spread = clampDeg(motion.toeSpreadDeg[d], -12.0f, 12.0f);
            // Positive flexion moves toes downward (positive X rotation).
            glm::quat& q = pose.localRotations[static_cast<size_t>(prox[d])];
            q = composeLocal(q, glm::radians(flex * 0.80f), glm::vec3(1, 0, 0));
            q = composeLocal(q, glm::radians(sx * spreadSign[d] * spread +
                                             (d == 0 ? sx * halluxAbd : 0.0f)),
                             glm::vec3(0, 0, 1));
            if (mid[d] == CharacterBoneId::Root) continue;
            glm::quat& m = pose.localRotations[static_cast<size_t>(mid[d])];
            m = composeLocal(m, glm::radians(flex * 0.85f), glm::vec3(1, 0, 0));
            glm::quat& e = pose.localRotations[static_cast<size_t>(dist[d])];
            e = composeLocal(e, glm::radians(flex * 0.65f), glm::vec3(1, 0, 0));
        }
    }
    return pose;
}
