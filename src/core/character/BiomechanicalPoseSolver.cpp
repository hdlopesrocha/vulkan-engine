#include "src/core/character/BiomechanicalPoseSolver.hpp"

#include <algorithm>
#include <cmath>

#include <glm/gtc/constants.hpp>
#include <glm/gtx/quaternion.hpp>

namespace {

glm::quat rotationAbout(const glm::quat& base, float angleRadians,
                        const glm::vec3& axis) {
    if (std::abs(angleRadians) < 1.0e-9f) return glm::normalize(base);
    return glm::normalize(glm::angleAxis(angleRadians, axis) * base);
}

float quatAngle(const glm::quat& q) {
    return 2.0f * std::acos(std::clamp(std::abs(glm::normalize(q).w),
                                      0.0f, 1.0f));
}

float clamp01(float v) {
    return std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.0f;
}

}  // namespace

float BiomechanicalPoseSolver::shoulderElevationDegrees(
    const SkeletonPose& pose, bool left) {
    // Evaluate with a temporary default-scale skeleton is not available here;
    // this helper derives elevation directly from the authored shoulder local
    // rotation (pitch + abduction components), which is independent of the
    // rest pose and deterministic.
    const CharacterBoneId shoulder =
        left ? CharacterBoneId::LeftShoulder : CharacterBoneId::RightShoulder;
    const glm::quat q = glm::normalize(
        pose.localRotations[static_cast<size_t>(shoulder)]);
    const glm::vec3 euler = glm::eulerAngles(q);
    const float pitch = std::abs(euler.x);
    const float roll = std::abs(euler.z);
    // Shoulder flexion (pitch) and abduction (roll) both elevate the arm.
    // Clamp to the anatomical 0..180 degree envelope.
    return std::clamp(glm::degrees(std::sqrt(pitch * pitch * 0.75f +
                                             roll * roll)), 0.0f, 180.0f);
}

float BiomechanicalPoseSolver::forearmTwistRadians(const SkeletonPose& pose,
                                                   bool left) {
    const CharacterBoneId wrist =
        left ? CharacterBoneId::LeftWrist : CharacterBoneId::RightWrist;
    const glm::vec3 euler = glm::eulerAngles(glm::normalize(
        pose.localRotations[static_cast<size_t>(wrist)]));
    return std::clamp(euler.y, glm::radians(-60.0f), glm::radians(60.0f));
}

void BiomechanicalPoseSolver::applyCoupledDetailMotion(
    const CharacterSkeleton& skeleton, const CharacterAnatomyProfile& profile,
    SkeletonPose& pose) {
    (void)skeleton;
    (void)profile;
    const float strength = clamp01(profile.biomechanics.correctiveConstraintStrength);
    (void)strength;

    // Scapulothoracic rhythm: 2:1 glenohumeral-to-scapulothoracic style
    // coupling approximated from shoulder elevation. Clavicle and scapula are
    // siblings under Chest in the legacy hierarchy, so the shoulder joint also
    // receives a small glenoid translation to keep the arm chain coherent.
    for (int side = 0; side < 2; ++side) {
        const bool left = side == 0;
        const float s = left ? 1.0f : -1.0f;
        const float elevation =
            shoulderElevationDegrees(pose, left) - 7.0f;
        const float elev = std::max(0.0f, elevation);
        const float clavicleDeg =
            std::clamp(elev * 0.16f, 0.0f, 26.0f);
        const float scapulaDeg =
            std::clamp(elev * 0.12f, 0.0f, 20.0f);
        const float protractionDeg =
            std::clamp(elev * 0.06f, 0.0f, 12.0f);
        const CharacterBoneId clavicle =
            left ? CharacterBoneId::LeftClavicle
                 : CharacterBoneId::RightClavicle;
        const CharacterBoneId scapula =
            left ? CharacterBoneId::LeftScapula
                 : CharacterBoneId::RightScapula;
        const CharacterBoneId shoulder =
            left ? CharacterBoneId::LeftShoulder
                 : CharacterBoneId::RightShoulder;
        pose.localRotations[static_cast<size_t>(clavicle)] =
            rotationAbout(pose.localRotations[static_cast<size_t>(clavicle)],
                          glm::radians(s * clavicleDeg),
                          glm::vec3(0.0f, 0.0f, 1.0f));
        pose.localRotations[static_cast<size_t>(clavicle)] =
            rotationAbout(pose.localRotations[static_cast<size_t>(clavicle)],
                          glm::radians(s * protractionDeg * 0.55f),
                          glm::vec3(0.0f, 1.0f, 0.0f));
        pose.localRotations[static_cast<size_t>(scapula)] =
            rotationAbout(pose.localRotations[static_cast<size_t>(scapula)],
                          glm::radians(s * scapulaDeg),
                          glm::vec3(0.0f, 0.0f, 1.0f));
        pose.localRotations[static_cast<size_t>(scapula)] =
            rotationAbout(pose.localRotations[static_cast<size_t>(scapula)],
                          glm::radians(s * protractionDeg * 0.8f),
                          glm::vec3(0.0f, 1.0f, 0.0f));
        const float glenoidLift = 0.0045f * (elev / 110.0f);
        const float glenoidOut = 0.0020f * (elev / 110.0f);
        pose.localOffsets[static_cast<size_t>(shoulder)] +=
            glm::vec3(s * glenoidOut, glenoidLift, 0.0f);
    }

    // Distributive axial follow-through. Only identity detail bones are
    // coupled so explicit authored detail rotations (gait, forward bend) keep
    // their intended values.
    auto distribute = [&](CharacterBoneId source,
                          std::initializer_list<CharacterBoneId> targets,
                          float fraction) {
        const glm::quat q =
            glm::normalize(pose.localRotations[static_cast<size_t>(source)]);
        const float angle = quatAngle(q);
        if (angle < 1.0e-4f) return;
        const glm::vec3 axis = glm::axis(q);
        if (!std::isfinite(axis.x) || glm::length(axis) < 1.0e-5f) return;
        for (CharacterBoneId target : targets) {
            const size_t idx = static_cast<size_t>(target);
            if (quatAngle(pose.localRotations[idx]) > 1.0e-3f) continue;
            pose.localRotations[idx] = glm::normalize(
                glm::angleAxis(angle * fraction, glm::normalize(axis)));
        }
    };
    distribute(CharacterBoneId::Spine,
               {CharacterBoneId::Lumbar1, CharacterBoneId::Lumbar2,
                CharacterBoneId::Lumbar3, CharacterBoneId::Lumbar4,
                CharacterBoneId::Lumbar5}, 0.14f);
    distribute(CharacterBoneId::Chest,
               {CharacterBoneId::Thoracic1, CharacterBoneId::Thoracic2,
                CharacterBoneId::Thoracic3, CharacterBoneId::Thoracic4,
                CharacterBoneId::Thoracic5, CharacterBoneId::Thoracic6,
                CharacterBoneId::Thoracic7, CharacterBoneId::Thoracic8,
                CharacterBoneId::Thoracic9, CharacterBoneId::Thoracic10,
                CharacterBoneId::Thoracic11, CharacterBoneId::Thoracic12},
               0.12f);
    distribute(CharacterBoneId::Neck,
               {CharacterBoneId::Cervical1, CharacterBoneId::Cervical2,
                CharacterBoneId::Cervical3, CharacterBoneId::Cervical4,
                CharacterBoneId::Cervical5, CharacterBoneId::Cervical6,
                CharacterBoneId::Cervical7}, 0.16f);

    // Forearm pronation/supination: wrist local-Y twist drives radius and
    // ulna pivot rotation so the detailed forearm bones follow the hand.
    for (int side = 0; side < 2; ++side) {
        const bool left = side == 0;
        const float twist = forearmTwistRadians(pose, left);
        if (std::abs(twist) < 1.0e-4f) continue;
        const CharacterBoneId radius =
            left ? CharacterBoneId::LeftRadius : CharacterBoneId::RightRadius;
        const CharacterBoneId ulna =
            left ? CharacterBoneId::LeftUlna : CharacterBoneId::RightUlna;
        const float s = left ? 1.0f : -1.0f;
        pose.localRotations[static_cast<size_t>(radius)] =
            rotationAbout(pose.localRotations[static_cast<size_t>(radius)],
                          s * twist * 0.55f, glm::vec3(0.0f, 1.0f, 0.0f));
        pose.localRotations[static_cast<size_t>(ulna)] =
            rotationAbout(pose.localRotations[static_cast<size_t>(ulna)],
                          s * twist * 0.35f, glm::vec3(0.0f, 1.0f, 0.0f));
    }

    // Subtalar foot invert/eversion and knee patella tracking.
    for (int side = 0; side < 2; ++side) {
        const bool left = side == 0;
        const float s = left ? 1.0f : -1.0f;
        const CharacterBoneId ankle =
            left ? CharacterBoneId::LeftAnkle : CharacterBoneId::RightAnkle;
        const CharacterBoneId tarsals =
            left ? CharacterBoneId::LeftTarsals : CharacterBoneId::RightTarsals;
        const glm::vec3 ankleEuler = glm::eulerAngles(glm::normalize(
            pose.localRotations[static_cast<size_t>(ankle)]));
        const float inversion = std::clamp(ankleEuler.z * 0.35f +
                                           ankleEuler.y * 0.25f * s,
                                           glm::radians(-14.0f),
                                           glm::radians(14.0f));
        pose.localRotations[static_cast<size_t>(tarsals)] =
            rotationAbout(pose.localRotations[static_cast<size_t>(tarsals)],
                          inversion, glm::vec3(0.0f, 0.0f, 1.0f));
        const CharacterBoneId knee =
            left ? CharacterBoneId::LeftKnee : CharacterBoneId::RightKnee;
        const CharacterBoneId patella =
            left ? CharacterBoneId::LeftPatella
                 : CharacterBoneId::RightPatella;
        const float kneeRad = 2.0f * std::acos(std::clamp(
            std::abs(glm::normalize(
                pose.localRotations[static_cast<size_t>(knee)]).w),
            0.0f, 1.0f));
        // Patella follows ~35% of knee flexion and glides anteriorly.
        const float patellaAngle = std::clamp(kneeRad * 0.35f, 0.0f,
                                              glm::radians(45.0f));
        const glm::quat qKnee = glm::normalize(
            pose.localRotations[static_cast<size_t>(knee)]);
        const glm::vec3 axis = quatAngle(qKnee) > 1.0e-5f
            ? glm::normalize(glm::axis(qKnee)) : glm::vec3(1.0f, 0.0f, 0.0f);
        pose.localRotations[static_cast<size_t>(patella)] =
            rotationAbout(pose.localRotations[static_cast<size_t>(patella)],
                          patellaAngle, axis);
        pose.localOffsets[static_cast<size_t>(patella)] +=
            glm::vec3(0.0f, 0.0f, 0.004f * (kneeRad / 1.6f));
    }
}

SkeletonPose BiomechanicalPoseSolver::solve(
    const CharacterSkeleton& skeleton, const CharacterAnatomyProfile& profile,
    const SkeletonPose& inputPose, uint32_t* outCorrectionCount) {
    SkeletonPose pose = inputPose;
    skeleton.clampPose(pose);
    if (profile.biomechanics.articulationCouplingEnabled) {
        applyCoupledDetailMotion(skeleton, profile, pose);
        skeleton.clampPose(pose);
    }

    uint32_t corrections = 0u;
    const CharacterBiomechanicsProfile& bio = profile.biomechanics;
    if (bio.correctiveConstraintsEnabled &&
        bio.correctiveConstraintStrength > 1.0e-4f) {
        const float strength = clamp01(bio.correctiveConstraintStrength);
        const BodyProportions& prop = profile.proportions;
        const float torsoHalfWidth =
            std::max(prop.chestWidth, prop.waistWidth) * 0.5f * 0.88f;
        const float torsoHalfDepth =
            std::max(prop.chestDepth, prop.waistDepth) * 0.5f * 0.90f;
        for (int iteration = 0; iteration < 5; ++iteration) {
            const auto world = skeleton.evaluateWorld(pose);
            bool changed = false;
            for (int side = 0; side < 2; ++side) {
                const bool left = side == 0;
                const float s = left ? 1.0f : -1.0f;
                const CharacterBoneId shoulder =
                    left ? CharacterBoneId::LeftShoulder
                         : CharacterBoneId::RightShoulder;
                const CharacterBoneId elbow =
                    left ? CharacterBoneId::LeftElbow
                         : CharacterBoneId::RightElbow;
                const glm::vec3 sh =
                    skeleton.boneWorldPosition(world, shoulder);
                const glm::vec3 el =
                    skeleton.boneWorldPosition(world, elbow);
                const glm::vec3 spine =
                    skeleton.boneWorldPosition(world, CharacterBoneId::Spine);
                const glm::vec3 chest =
                    skeleton.boneWorldPosition(world, CharacterBoneId::Chest);
                bool penetrating = false;
                for (float t = 0.25f; t <= 0.85f; t += 0.20f) {
                    const glm::vec3 p = glm::mix(sh, el, t);
                    const float torsoY = glm::mix(spine.y, chest.y, t);
                    if (p.y < spine.y - 0.12f || p.y > chest.y + 0.14f)
                        continue;
                    const glm::vec3 center(0.0f, torsoY, 0.0f);
                    const float dx = (p.x - center.x) /
                                     std::max(torsoHalfWidth, 0.06f);
                    const float dz = (p.z - center.z) /
                                     std::max(torsoHalfDepth, 0.06f);
                    const float r = std::sqrt(dx * dx + dz * dz);
                    // Include an arm soft-tissue radius allowance (~4 cm).
                    const float clearance = 0.040f /
                        std::max(torsoHalfWidth, 0.06f);
                    if (r < 1.0f - clearance) penetrating = true;
                }
                if (penetrating) {
                    const float step = glm::radians(7.0f * strength);
                    pose.localRotations[static_cast<size_t>(shoulder)] =
                        glm::normalize(
                            glm::angleAxis(step * s, glm::vec3(0.0f, 0.0f, 1.0f)) *
                            pose.localRotations[static_cast<size_t>(shoulder)]);
                    changed = true;
                    ++corrections;
                }
            }
            // Prevent severe bilateral knee/thigh crossing.
            const glm::vec3 kneeL = skeleton.boneWorldPosition(
                world, CharacterBoneId::LeftKnee);
            const glm::vec3 kneeR = skeleton.boneWorldPosition(
                world, CharacterBoneId::RightKnee);
            const bool crossed = kneeL.x < kneeR.x + 0.015f &&
                                 glm::length(kneeL - kneeR) < 0.09f;
            if (crossed) {
                const float step = glm::radians(6.0f * strength);
                for (int side = 0; side < 2; ++side) {
                    const bool left = side == 0;
                    const float s = left ? 1.0f : -1.0f;
                    const CharacterBoneId hip =
                        left ? CharacterBoneId::LeftHip
                             : CharacterBoneId::RightHip;
                    pose.localRotations[static_cast<size_t>(hip)] =
                        glm::normalize(
                            glm::angleAxis(step * s, glm::vec3(0.0f, 0.0f, 1.0f)) *
                            pose.localRotations[static_cast<size_t>(hip)]);
                    ++corrections;
                }
                changed = true;
            }
            skeleton.clampPose(pose);
            if (!changed) break;
        }
    }
    if (outCorrectionCount) *outCorrectionCount = corrections;
    return pose;
}
