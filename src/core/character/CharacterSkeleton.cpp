#include "src/core/character/CharacterSkeleton.hpp"

#include <cmath>

namespace {

JointConstraint makeJoint(JointType type, bool constrained,
                          const glm::vec3& minDeg, const glm::vec3& maxDeg,
                          float stiffness = 1.0f, float damping = 0.15f,
                          const glm::vec3& axis = glm::vec3(1.0f, 0.0f, 0.0f)) {
    JointConstraint joint;
    joint.type = type;
    joint.constrained = constrained;
    joint.limitMinDeg = minDeg;
    joint.limitMaxDeg = maxDeg;
    joint.stiffness = stiffness;
    joint.damping = damping;
    joint.rotationAxis = axis;
    joint.sanitize();
    return joint;
}

JointConstraint unconstrained(JointType type, float stiffness, float damping) {
    return makeJoint(type, false, glm::vec3(-180.0f), glm::vec3(180.0f),
                     stiffness, damping);
}

JointConstraint vertebral(float xRange, float yRange, float zRange) {
    return makeJoint(JointType::Vertebral, true,
                     glm::vec3(-xRange, -yRange, -zRange),
                     glm::vec3(xRange, yRange, zRange), 1.2f, 0.25f);
}

JointConstraint fingerHinge(float minDeg, float maxDeg) {
    return makeJoint(JointType::Hinge, true,
                     glm::vec3(minDeg, -6.0f, -8.0f),
                     glm::vec3(maxDeg, 6.0f, 8.0f), 0.55f, 0.08f);
}

JointConstraint toeHinge(float minDeg, float maxDeg) {
    return makeJoint(JointType::Hinge, true,
                     glm::vec3(minDeg, -4.0f, -5.0f),
                     glm::vec3(maxDeg, 4.0f, 5.0f), 0.65f, 0.10f);
}

struct RestBone {
    CharacterBoneId id;
    int parentEnum;  // -1 for root
    glm::vec3 worldRest;
    JointConstraint joint;
};

}  // namespace

CharacterSkeleton::CharacterSkeleton() {
    // Primary hierarchy (original 18 bones) keeps exact legacy rest offsets.
    JointConstraint rootJoint = unconstrained(JointType::BallAndSocket, 1.0f, 0.1f);
    JointConstraint pelvisJoint = makeJoint(
        JointType::Gliding, true, glm::vec3(-8.0f, -20.0f, -8.0f),
        glm::vec3(8.0f, 20.0f, 8.0f), 1.0f, 0.2f);
    JointConstraint spineJoint = makeJoint(
        JointType::Vertebral, true, glm::vec3(-25.0f, -25.0f, -20.0f),
        glm::vec3(30.0f, 25.0f, 20.0f), 1.2f, 0.25f);
    JointConstraint chestJoint = makeJoint(
        JointType::Vertebral, true, glm::vec3(-20.0f, -30.0f, -18.0f),
        glm::vec3(25.0f, 30.0f, 18.0f), 1.2f, 0.25f);
    JointConstraint neckJoint = makeJoint(
        JointType::Condyloid, true, glm::vec3(-35.0f, -50.0f, -30.0f),
        glm::vec3(35.0f, 50.0f, 30.0f), 1.6f, 0.35f);
    JointConstraint shoulderJoint = makeJoint(
        JointType::BallAndSocket, true, glm::vec3(-120.0f, -70.0f, -80.0f),
        glm::vec3(70.0f, 70.0f, 80.0f), 0.80f, 0.20f);
    JointConstraint elbowJoint = makeJoint(
        JointType::Hinge, true, glm::vec3(-150.0f, 0.0f, 0.0f),
        glm::vec3(0.0f, 0.0f, 0.0f), 0.90f, 0.15f);
    JointConstraint wristJoint = makeJoint(
        JointType::Condyloid, true, glm::vec3(-60.0f, -45.0f, -35.0f),
        glm::vec3(60.0f, 45.0f, 35.0f), 0.75f, 0.15f);
    JointConstraint hipJoint = makeJoint(
        JointType::BallAndSocket, true, glm::vec3(-80.0f, -45.0f, -35.0f),
        glm::vec3(40.0f, 45.0f, 35.0f), 1.15f, 0.20f);
    JointConstraint kneeJoint = makeJoint(
        JointType::Hinge, true, glm::vec3(0.0f, 0.0f, 0.0f),
        glm::vec3(150.0f, 0.0f, 0.0f), 1.20f, 0.20f);
    JointConstraint ankleJoint = makeJoint(
        JointType::Condyloid, true, glm::vec3(-50.0f, -30.0f, -25.0f),
        glm::vec3(40.0f, 30.0f, 25.0f), 1.00f, 0.15f);

    JointConstraint skullJoint = makeJoint(
        JointType::Gliding, true, glm::vec3(-8.0f, -8.0f, -8.0f),
        glm::vec3(8.0f, 8.0f, 8.0f), 1.4f, 0.25f);
    JointConstraint mandibleJoint = makeJoint(
        JointType::Hinge, true, glm::vec3(-5.0f, -5.0f, -3.0f),
        glm::vec3(32.0f, 5.0f, 3.0f), 1.0f, 0.20f);
    JointConstraint sacrumJoint = makeJoint(
        JointType::Gliding, true, glm::vec3(-5.0f, -5.0f, -5.0f),
        glm::vec3(5.0f, 5.0f, 5.0f), 1.4f, 0.25f);
    JointConstraint ribJoint = makeJoint(
        JointType::Gliding, true, glm::vec3(-5.0f, -5.0f, -8.0f),
        glm::vec3(5.0f, 5.0f, 8.0f), 1.1f, 0.3f);
    JointConstraint sternumJoint = makeJoint(
        JointType::Gliding, true, glm::vec3(-4.0f, -4.0f, -4.0f),
        glm::vec3(4.0f, 4.0f, 4.0f), 1.2f, 0.25f);
    JointConstraint clavicleJoint = makeJoint(
        JointType::Saddle, true, glm::vec3(-15.0f, -15.0f, -10.0f),
        glm::vec3(25.0f, 20.0f, 15.0f), 0.9f, 0.18f);
    JointConstraint scapulaJoint = makeJoint(
        JointType::Gliding, true, glm::vec3(-15.0f, -20.0f, -15.0f),
        glm::vec3(15.0f, 20.0f, 15.0f), 0.9f, 0.20f);
    JointConstraint longBoneBall = makeJoint(
        JointType::BallAndSocket, true, glm::vec3(-60.0f, -30.0f, -30.0f),
        glm::vec3(60.0f, 30.0f, 30.0f), 1.0f, 0.15f);
    JointConstraint pivotJoint = makeJoint(
        JointType::Pivot, true, glm::vec3(-12.0f, -30.0f, -10.0f),
        glm::vec3(12.0f, 30.0f, 10.0f), 0.9f, 0.14f);
    JointConstraint glidingSmall = makeJoint(
        JointType::Gliding, true, glm::vec3(-8.0f, -8.0f, -8.0f),
        glm::vec3(8.0f, 8.0f, 8.0f), 1.0f, 0.2f);
    JointConstraint carpalJoint = makeJoint(
        JointType::Condyloid, true, glm::vec3(-25.0f, -15.0f, -20.0f),
        glm::vec3(25.0f, 15.0f, 20.0f), 0.65f, 0.10f);
    JointConstraint metacarpalJoint = makeJoint(
        JointType::Saddle, true, glm::vec3(-15.0f, -12.0f, -18.0f),
        glm::vec3(15.0f, 12.0f, 18.0f), 0.55f, 0.08f);
    JointConstraint thumbJoint = makeJoint(
        JointType::Saddle, true, glm::vec3(-60.0f, -45.0f, -60.0f),
        glm::vec3(60.0f, 45.0f, 60.0f), 0.55f, 0.08f);
    JointConstraint patellaJoint = makeJoint(
        JointType::Gliding, true, glm::vec3(-5.0f, -3.0f, -4.0f),
        glm::vec3(5.0f, 3.0f, 4.0f), 1.1f, 0.18f);
    JointConstraint tibiaJoint = makeJoint(
        JointType::Gliding, true, glm::vec3(-4.0f, -4.0f, -4.0f),
        glm::vec3(4.0f, 4.0f, 4.0f), 1.1f, 0.2f);
    JointConstraint tarsalJoint = makeJoint(
        JointType::Condyloid, true, glm::vec3(-30.0f, -18.0f, -18.0f),
        glm::vec3(30.0f, 18.0f, 18.0f), 0.85f, 0.14f);
    JointConstraint metatarsalJoint = makeJoint(
        JointType::Gliding, true, glm::vec3(-10.0f, -8.0f, -8.0f),
        glm::vec3(10.0f, 8.0f, 8.0f), 0.85f, 0.14f);

    const JointConstraint cervicalJoint = vertebral(12.0f, 22.0f, 12.0f);
    const JointConstraint thoracicJoint = vertebral(8.0f, 10.0f, 8.0f);
    const JointConstraint lumbarJoint = vertebral(12.0f, 10.0f, 10.0f);
    const JointConstraint fingerProximal = fingerHinge(-100.0f, 10.0f);
    const JointConstraint fingerMiddle = fingerHinge(-110.0f, 5.0f);
    const JointConstraint fingerDistal = fingerHinge(-80.0f, 5.0f);
    const JointConstraint toeProximal = toeHinge(-45.0f, 25.0f);
    const JointConstraint toeMiddle = toeHinge(-55.0f, 20.0f);
    const JointConstraint toeDistal = toeHinge(-50.0f, 20.0f);

    // World rest positions for the ~1.75 m standing human (Y up, +Z front,
    // +X anatomical left).
    const RestBone table[] = {
        // Original 18 primary bones.
        {CharacterBoneId::Root, -1, {0.0f, 0.0f, 0.0f}, rootJoint},
        {CharacterBoneId::Pelvis, static_cast<int>(CharacterBoneId::Root),
         {0.0f, 0.97f, 0.0f}, pelvisJoint},
        {CharacterBoneId::Spine, static_cast<int>(CharacterBoneId::Pelvis),
         {0.0f, 1.09f, 0.0f}, spineJoint},
        {CharacterBoneId::Chest, static_cast<int>(CharacterBoneId::Spine),
         {0.0f, 1.29f, 0.0f}, chestJoint},
        {CharacterBoneId::Neck, static_cast<int>(CharacterBoneId::Chest),
         {0.0f, 1.55f, 0.0f}, neckJoint},
        {CharacterBoneId::Head, static_cast<int>(CharacterBoneId::Neck),
         {0.0f, 1.64f, 0.0f}, neckJoint},
        {CharacterBoneId::LeftShoulder,
         static_cast<int>(CharacterBoneId::Chest),
         {0.205f, 1.48f, 0.0f}, shoulderJoint},
        {CharacterBoneId::LeftElbow,
         static_cast<int>(CharacterBoneId::LeftShoulder),
         {0.205f, 1.21f, 0.0f}, elbowJoint},
        {CharacterBoneId::LeftWrist,
         static_cast<int>(CharacterBoneId::LeftElbow),
         {0.205f, 0.97f, 0.0f}, wristJoint},
        {CharacterBoneId::RightShoulder,
         static_cast<int>(CharacterBoneId::Chest),
         {-0.205f, 1.48f, 0.0f}, shoulderJoint},
        {CharacterBoneId::RightElbow,
         static_cast<int>(CharacterBoneId::RightShoulder),
         {-0.205f, 1.21f, 0.0f}, elbowJoint},
        {CharacterBoneId::RightWrist,
         static_cast<int>(CharacterBoneId::RightElbow),
         {-0.205f, 0.97f, 0.0f}, wristJoint},
        {CharacterBoneId::LeftHip,
         static_cast<int>(CharacterBoneId::Pelvis),
         {0.09f, 0.95f, 0.0f}, hipJoint},
        {CharacterBoneId::LeftKnee,
         static_cast<int>(CharacterBoneId::LeftHip),
         {0.09f, 0.50f, 0.0f}, kneeJoint},
        {CharacterBoneId::LeftAnkle,
         static_cast<int>(CharacterBoneId::LeftKnee),
         {0.09f, 0.08f, 0.0f}, ankleJoint},
        {CharacterBoneId::RightHip,
         static_cast<int>(CharacterBoneId::Pelvis),
         {-0.09f, 0.95f, 0.0f}, hipJoint},
        {CharacterBoneId::RightKnee,
         static_cast<int>(CharacterBoneId::RightHip),
         {-0.09f, 0.50f, 0.0f}, kneeJoint},
        {CharacterBoneId::RightAnkle,
         static_cast<int>(CharacterBoneId::RightKnee),
         {-0.09f, 0.08f, 0.0f}, ankleJoint},
        // Axial detail.
        {CharacterBoneId::Skull, static_cast<int>(CharacterBoneId::Head),
         {0.0f, 1.70f, 0.01f}, skullJoint},
        {CharacterBoneId::Mandible, static_cast<int>(CharacterBoneId::Skull),
         {0.0f, 1.665f, 0.03f}, mandibleJoint},
        {CharacterBoneId::Sacrum, static_cast<int>(CharacterBoneId::Pelvis),
         {0.0f, 0.92f, -0.025f}, sacrumJoint},
        {CharacterBoneId::Cervical1,
         static_cast<int>(CharacterBoneId::Neck),
         {0.0f, 1.565f, 0.0f}, cervicalJoint},
        {CharacterBoneId::Cervical2,
         static_cast<int>(CharacterBoneId::Cervical1),
         {0.0f, 1.60f, 0.0f}, cervicalJoint},
        {CharacterBoneId::Cervical3,
         static_cast<int>(CharacterBoneId::Cervical2),
         {0.0f, 1.63f, 0.0f}, cervicalJoint},
        {CharacterBoneId::Thoracic1,
         static_cast<int>(CharacterBoneId::Chest),
         {0.0f, 1.33f, 0.0f}, thoracicJoint},
        {CharacterBoneId::Thoracic2,
         static_cast<int>(CharacterBoneId::Thoracic1),
         {0.0f, 1.40f, 0.0f}, thoracicJoint},
        {CharacterBoneId::Thoracic3,
         static_cast<int>(CharacterBoneId::Thoracic2),
         {0.0f, 1.47f, 0.0f}, thoracicJoint},
        {CharacterBoneId::Lumbar1,
         static_cast<int>(CharacterBoneId::Spine),
         {0.0f, 1.05f, 0.0f}, lumbarJoint},
        {CharacterBoneId::Lumbar2,
         static_cast<int>(CharacterBoneId::Lumbar1),
         {0.0f, 1.13f, 0.0f}, lumbarJoint},
        {CharacterBoneId::Lumbar3,
         static_cast<int>(CharacterBoneId::Lumbar2),
         {0.0f, 1.21f, 0.0f}, lumbarJoint},
        {CharacterBoneId::LeftRibsUpper,
         static_cast<int>(CharacterBoneId::Thoracic2),
         {0.065f, 1.42f, 0.01f}, ribJoint},
        {CharacterBoneId::LeftRibsLower,
         static_cast<int>(CharacterBoneId::LeftRibsUpper),
         {0.075f, 1.34f, 0.015f}, ribJoint},
        {CharacterBoneId::RightRibsUpper,
         static_cast<int>(CharacterBoneId::Thoracic2),
         {-0.065f, 1.42f, 0.01f}, ribJoint},
        {CharacterBoneId::RightRibsLower,
         static_cast<int>(CharacterBoneId::RightRibsUpper),
         {-0.075f, 1.34f, 0.015f}, ribJoint},
        {CharacterBoneId::Sternum,
         static_cast<int>(CharacterBoneId::Chest),
         {0.0f, 1.42f, 0.105f}, sternumJoint},
        // Shoulder girdle and arm detail.
        {CharacterBoneId::LeftClavicle,
         static_cast<int>(CharacterBoneId::Chest),
         {0.045f, 1.495f, 0.075f}, clavicleJoint},
        {CharacterBoneId::RightClavicle,
         static_cast<int>(CharacterBoneId::Chest),
         {-0.045f, 1.495f, 0.075f}, clavicleJoint},
        {CharacterBoneId::LeftScapula,
         static_cast<int>(CharacterBoneId::Chest),
         {0.145f, 1.455f, -0.09f}, scapulaJoint},
        {CharacterBoneId::RightScapula,
         static_cast<int>(CharacterBoneId::Chest),
         {-0.145f, 1.455f, -0.09f}, scapulaJoint},
        {CharacterBoneId::LeftHumerus,
         static_cast<int>(CharacterBoneId::LeftShoulder),
         {0.205f, 1.475f, 0.0f}, longBoneBall},
        {CharacterBoneId::RightHumerus,
         static_cast<int>(CharacterBoneId::RightShoulder),
         {-0.205f, 1.475f, 0.0f}, longBoneBall},
        {CharacterBoneId::LeftRadius,
         static_cast<int>(CharacterBoneId::LeftElbow),
         {0.225f, 1.205f, 0.008f}, pivotJoint},
        {CharacterBoneId::RightRadius,
         static_cast<int>(CharacterBoneId::RightElbow),
         {-0.225f, 1.205f, 0.008f}, pivotJoint},
        {CharacterBoneId::LeftUlna,
         static_cast<int>(CharacterBoneId::LeftElbow),
         {0.187f, 1.205f, -0.008f}, pivotJoint},
        {CharacterBoneId::RightUlna,
         static_cast<int>(CharacterBoneId::RightElbow),
         {-0.187f, 1.205f, -0.008f}, pivotJoint},
        // Left hand.
        {CharacterBoneId::LeftCarpals,
         static_cast<int>(CharacterBoneId::LeftWrist),
         {0.205f, 0.945f, 0.0f}, carpalJoint},
        {CharacterBoneId::RightCarpals,
         static_cast<int>(CharacterBoneId::RightWrist),
         {-0.205f, 0.945f, 0.0f}, carpalJoint},
        {CharacterBoneId::LeftMetacarpal1,
         static_cast<int>(CharacterBoneId::LeftCarpals),
         {0.233f, 0.940f, 0.012f}, metacarpalJoint},
        {CharacterBoneId::LeftMetacarpal2,
         static_cast<int>(CharacterBoneId::LeftCarpals),
         {0.229f, 0.942f, 0.004f}, metacarpalJoint},
        {CharacterBoneId::LeftMetacarpal3,
         static_cast<int>(CharacterBoneId::LeftCarpals),
         {0.212f, 0.942f, 0.004f}, metacarpalJoint},
        {CharacterBoneId::LeftMetacarpal4,
         static_cast<int>(CharacterBoneId::LeftCarpals),
         {0.195f, 0.942f, 0.002f}, metacarpalJoint},
        {CharacterBoneId::LeftMetacarpal5,
         static_cast<int>(CharacterBoneId::LeftCarpals),
         {0.178f, 0.942f, 0.0f}, metacarpalJoint},
        {CharacterBoneId::RightMetacarpal1,
         static_cast<int>(CharacterBoneId::RightCarpals),
         {-0.233f, 0.940f, 0.012f}, metacarpalJoint},
        {CharacterBoneId::RightMetacarpal2,
         static_cast<int>(CharacterBoneId::RightCarpals),
         {-0.229f, 0.942f, 0.004f}, metacarpalJoint},
        {CharacterBoneId::RightMetacarpal3,
         static_cast<int>(CharacterBoneId::RightCarpals),
         {-0.212f, 0.942f, 0.004f}, metacarpalJoint},
        {CharacterBoneId::RightMetacarpal4,
         static_cast<int>(CharacterBoneId::RightCarpals),
         {-0.195f, 0.942f, 0.002f}, metacarpalJoint},
        {CharacterBoneId::RightMetacarpal5,
         static_cast<int>(CharacterBoneId::RightCarpals),
         {-0.178f, 0.942f, 0.0f}, metacarpalJoint},
        {CharacterBoneId::LeftThumbProximal,
         static_cast<int>(CharacterBoneId::LeftMetacarpal1),
         {0.247f, 0.905f, 0.020f}, thumbJoint},
        {CharacterBoneId::LeftThumbDistal,
         static_cast<int>(CharacterBoneId::LeftThumbProximal),
         {0.253f, 0.877f, 0.026f}, fingerDistal},
        {CharacterBoneId::RightThumbProximal,
         static_cast<int>(CharacterBoneId::RightMetacarpal1),
         {-0.247f, 0.905f, 0.020f}, thumbJoint},
        {CharacterBoneId::RightThumbDistal,
         static_cast<int>(CharacterBoneId::RightThumbProximal),
         {-0.253f, 0.877f, 0.026f}, fingerDistal},
        {CharacterBoneId::LeftIndexProximal,
         static_cast<int>(CharacterBoneId::LeftMetacarpal2),
         {0.229f, 0.895f, 0.006f}, fingerProximal},
        {CharacterBoneId::LeftIndexMiddle,
         static_cast<int>(CharacterBoneId::LeftIndexProximal),
         {0.229f, 0.857f, 0.008f}, fingerMiddle},
        {CharacterBoneId::LeftIndexDistal,
         static_cast<int>(CharacterBoneId::LeftIndexMiddle),
         {0.229f, 0.831f, 0.010f}, fingerDistal},
        {CharacterBoneId::RightIndexProximal,
         static_cast<int>(CharacterBoneId::RightMetacarpal2),
         {-0.229f, 0.895f, 0.006f}, fingerProximal},
        {CharacterBoneId::RightIndexMiddle,
         static_cast<int>(CharacterBoneId::RightIndexProximal),
         {-0.229f, 0.857f, 0.008f}, fingerMiddle},
        {CharacterBoneId::RightIndexDistal,
         static_cast<int>(CharacterBoneId::RightIndexMiddle),
         {-0.229f, 0.831f, 0.010f}, fingerDistal},
        {CharacterBoneId::LeftMiddleProximal,
         static_cast<int>(CharacterBoneId::LeftMetacarpal3),
         {0.212f, 0.892f, 0.006f}, fingerProximal},
        {CharacterBoneId::LeftMiddleMiddle,
         static_cast<int>(CharacterBoneId::LeftMiddleProximal),
         {0.212f, 0.851f, 0.008f}, fingerMiddle},
        {CharacterBoneId::LeftMiddleDistal,
         static_cast<int>(CharacterBoneId::LeftMiddleMiddle),
         {0.212f, 0.823f, 0.010f}, fingerDistal},
        {CharacterBoneId::RightMiddleProximal,
         static_cast<int>(CharacterBoneId::RightMetacarpal3),
         {-0.212f, 0.892f, 0.006f}, fingerProximal},
        {CharacterBoneId::RightMiddleMiddle,
         static_cast<int>(CharacterBoneId::RightMiddleProximal),
         {-0.212f, 0.851f, 0.008f}, fingerMiddle},
        {CharacterBoneId::RightMiddleDistal,
         static_cast<int>(CharacterBoneId::RightMiddleMiddle),
         {-0.212f, 0.823f, 0.010f}, fingerDistal},
        {CharacterBoneId::LeftRingProximal,
         static_cast<int>(CharacterBoneId::LeftMetacarpal4),
         {0.195f, 0.896f, 0.004f}, fingerProximal},
        {CharacterBoneId::LeftRingMiddle,
         static_cast<int>(CharacterBoneId::LeftRingProximal),
         {0.195f, 0.860f, 0.006f}, fingerMiddle},
        {CharacterBoneId::LeftRingDistal,
         static_cast<int>(CharacterBoneId::LeftRingMiddle),
         {0.195f, 0.836f, 0.008f}, fingerDistal},
        {CharacterBoneId::RightRingProximal,
         static_cast<int>(CharacterBoneId::RightMetacarpal4),
         {-0.195f, 0.896f, 0.004f}, fingerProximal},
        {CharacterBoneId::RightRingMiddle,
         static_cast<int>(CharacterBoneId::RightRingProximal),
         {-0.195f, 0.860f, 0.006f}, fingerMiddle},
        {CharacterBoneId::RightRingDistal,
         static_cast<int>(CharacterBoneId::RightRingMiddle),
         {-0.195f, 0.836f, 0.008f}, fingerDistal},
        {CharacterBoneId::LeftLittleProximal,
         static_cast<int>(CharacterBoneId::LeftMetacarpal5),
         {0.178f, 0.902f, 0.002f}, fingerProximal},
        {CharacterBoneId::LeftLittleMiddle,
         static_cast<int>(CharacterBoneId::LeftLittleProximal),
         {0.178f, 0.871f, 0.004f}, fingerMiddle},
        {CharacterBoneId::LeftLittleDistal,
         static_cast<int>(CharacterBoneId::LeftLittleMiddle),
         {0.178f, 0.850f, 0.006f}, fingerDistal},
        {CharacterBoneId::RightLittleProximal,
         static_cast<int>(CharacterBoneId::RightMetacarpal5),
         {-0.178f, 0.902f, 0.002f}, fingerProximal},
        {CharacterBoneId::RightLittleMiddle,
         static_cast<int>(CharacterBoneId::RightLittleProximal),
         {-0.178f, 0.871f, 0.004f}, fingerMiddle},
        {CharacterBoneId::RightLittleDistal,
         static_cast<int>(CharacterBoneId::RightLittleMiddle),
         {-0.178f, 0.850f, 0.006f}, fingerDistal},
        // Leg detail.
        {CharacterBoneId::LeftFemur,
         static_cast<int>(CharacterBoneId::LeftHip),
         {0.09f, 0.935f, 0.0f}, longBoneBall},
        {CharacterBoneId::RightFemur,
         static_cast<int>(CharacterBoneId::RightHip),
         {-0.09f, 0.935f, 0.0f}, longBoneBall},
        {CharacterBoneId::LeftPatella,
         static_cast<int>(CharacterBoneId::LeftKnee),
         {0.09f, 0.505f, 0.052f}, patellaJoint},
        {CharacterBoneId::RightPatella,
         static_cast<int>(CharacterBoneId::RightKnee),
         {-0.09f, 0.505f, 0.052f}, patellaJoint},
        {CharacterBoneId::LeftTibia,
         static_cast<int>(CharacterBoneId::LeftKnee),
         {0.09f, 0.485f, 0.0f}, tibiaJoint},
        {CharacterBoneId::RightTibia,
         static_cast<int>(CharacterBoneId::RightKnee),
         {-0.09f, 0.485f, 0.0f}, tibiaJoint},
        {CharacterBoneId::LeftFibula,
         static_cast<int>(CharacterBoneId::LeftTibia),
         {0.114f, 0.475f, -0.008f}, glidingSmall},
        {CharacterBoneId::RightFibula,
         static_cast<int>(CharacterBoneId::RightTibia),
         {-0.114f, 0.475f, -0.008f}, glidingSmall},
        {CharacterBoneId::LeftTarsals,
         static_cast<int>(CharacterBoneId::LeftAnkle),
         {0.09f, 0.062f, -0.018f}, tarsalJoint},
        {CharacterBoneId::RightTarsals,
         static_cast<int>(CharacterBoneId::RightAnkle),
         {-0.09f, 0.062f, -0.018f}, tarsalJoint},
        {CharacterBoneId::LeftMetatarsal1,
         static_cast<int>(CharacterBoneId::LeftTarsals),
         {0.068f, 0.042f, 0.008f}, metatarsalJoint},
        {CharacterBoneId::LeftMetatarsal2,
         static_cast<int>(CharacterBoneId::LeftTarsals),
         {0.082f, 0.040f, 0.010f}, metatarsalJoint},
        {CharacterBoneId::LeftMetatarsal3,
         static_cast<int>(CharacterBoneId::LeftTarsals),
         {0.096f, 0.039f, 0.008f}, metatarsalJoint},
        {CharacterBoneId::LeftMetatarsal4,
         static_cast<int>(CharacterBoneId::LeftTarsals),
         {0.109f, 0.038f, 0.004f}, metatarsalJoint},
        {CharacterBoneId::LeftMetatarsal5,
         static_cast<int>(CharacterBoneId::LeftTarsals),
         {0.121f, 0.037f, -0.002f}, metatarsalJoint},
        {CharacterBoneId::RightMetatarsal1,
         static_cast<int>(CharacterBoneId::RightTarsals),
         {-0.068f, 0.042f, 0.008f}, metatarsalJoint},
        {CharacterBoneId::RightMetatarsal2,
         static_cast<int>(CharacterBoneId::RightTarsals),
         {-0.082f, 0.040f, 0.010f}, metatarsalJoint},
        {CharacterBoneId::RightMetatarsal3,
         static_cast<int>(CharacterBoneId::RightTarsals),
         {-0.096f, 0.039f, 0.008f}, metatarsalJoint},
        {CharacterBoneId::RightMetatarsal4,
         static_cast<int>(CharacterBoneId::RightTarsals),
         {-0.109f, 0.038f, 0.004f}, metatarsalJoint},
        {CharacterBoneId::RightMetatarsal5,
         static_cast<int>(CharacterBoneId::RightTarsals),
         {-0.121f, 0.037f, -0.002f}, metatarsalJoint},
        {CharacterBoneId::LeftHalluxProximal,
         static_cast<int>(CharacterBoneId::LeftMetatarsal1),
         {0.068f, 0.026f, 0.050f}, toeProximal},
        {CharacterBoneId::LeftHalluxDistal,
         static_cast<int>(CharacterBoneId::LeftHalluxProximal),
         {0.068f, 0.023f, 0.082f}, toeDistal},
        {CharacterBoneId::RightHalluxProximal,
         static_cast<int>(CharacterBoneId::RightMetatarsal1),
         {-0.068f, 0.026f, 0.050f}, toeProximal},
        {CharacterBoneId::RightHalluxDistal,
         static_cast<int>(CharacterBoneId::RightHalluxProximal),
         {-0.068f, 0.023f, 0.082f}, toeDistal},
        {CharacterBoneId::LeftToe2Proximal,
         static_cast<int>(CharacterBoneId::LeftMetatarsal2),
         {0.082f, 0.025f, 0.054f}, toeProximal},
        {CharacterBoneId::LeftToe2Middle,
         static_cast<int>(CharacterBoneId::LeftToe2Proximal),
         {0.082f, 0.022f, 0.075f}, toeMiddle},
        {CharacterBoneId::LeftToe2Distal,
         static_cast<int>(CharacterBoneId::LeftToe2Middle),
         {0.082f, 0.020f, 0.090f}, toeDistal},
        {CharacterBoneId::RightToe2Proximal,
         static_cast<int>(CharacterBoneId::RightMetatarsal2),
         {-0.082f, 0.025f, 0.054f}, toeProximal},
        {CharacterBoneId::RightToe2Middle,
         static_cast<int>(CharacterBoneId::RightToe2Proximal),
         {-0.082f, 0.022f, 0.075f}, toeMiddle},
        {CharacterBoneId::RightToe2Distal,
         static_cast<int>(CharacterBoneId::RightToe2Middle),
         {-0.082f, 0.020f, 0.090f}, toeDistal},
        {CharacterBoneId::LeftToe3Proximal,
         static_cast<int>(CharacterBoneId::LeftMetatarsal3),
         {0.096f, 0.025f, 0.052f}, toeProximal},
        {CharacterBoneId::LeftToe3Middle,
         static_cast<int>(CharacterBoneId::LeftToe3Proximal),
         {0.096f, 0.022f, 0.071f}, toeMiddle},
        {CharacterBoneId::LeftToe3Distal,
         static_cast<int>(CharacterBoneId::LeftToe3Middle),
         {0.096f, 0.020f, 0.084f}, toeDistal},
        {CharacterBoneId::RightToe3Proximal,
         static_cast<int>(CharacterBoneId::RightMetatarsal3),
         {-0.096f, 0.025f, 0.052f}, toeProximal},
        {CharacterBoneId::RightToe3Middle,
         static_cast<int>(CharacterBoneId::RightToe3Proximal),
         {-0.096f, 0.022f, 0.071f}, toeMiddle},
        {CharacterBoneId::RightToe3Distal,
         static_cast<int>(CharacterBoneId::RightToe3Middle),
         {-0.096f, 0.020f, 0.084f}, toeDistal},
        {CharacterBoneId::LeftToe4Proximal,
         static_cast<int>(CharacterBoneId::LeftMetatarsal4),
         {0.109f, 0.025f, 0.046f}, toeProximal},
        {CharacterBoneId::LeftToe4Middle,
         static_cast<int>(CharacterBoneId::LeftToe4Proximal),
         {0.109f, 0.022f, 0.062f}, toeMiddle},
        {CharacterBoneId::LeftToe4Distal,
         static_cast<int>(CharacterBoneId::LeftToe4Middle),
         {0.109f, 0.020f, 0.073f}, toeDistal},
        {CharacterBoneId::RightToe4Proximal,
         static_cast<int>(CharacterBoneId::RightMetatarsal4),
         {-0.109f, 0.025f, 0.046f}, toeProximal},
        {CharacterBoneId::RightToe4Middle,
         static_cast<int>(CharacterBoneId::RightToe4Proximal),
         {-0.109f, 0.022f, 0.062f}, toeMiddle},
        {CharacterBoneId::RightToe4Distal,
         static_cast<int>(CharacterBoneId::RightToe4Middle),
         {-0.109f, 0.020f, 0.073f}, toeDistal},
        {CharacterBoneId::LeftToe5Proximal,
         static_cast<int>(CharacterBoneId::LeftMetatarsal5),
         {0.121f, 0.025f, 0.038f}, toeProximal},
        {CharacterBoneId::LeftToe5Middle,
         static_cast<int>(CharacterBoneId::LeftToe5Proximal),
         {0.121f, 0.022f, 0.052f}, toeMiddle},
        {CharacterBoneId::LeftToe5Distal,
         static_cast<int>(CharacterBoneId::LeftToe5Middle),
         {0.121f, 0.020f, 0.061f}, toeDistal},
        {CharacterBoneId::RightToe5Proximal,
         static_cast<int>(CharacterBoneId::RightMetatarsal5),
         {-0.121f, 0.025f, 0.038f}, toeProximal},
        {CharacterBoneId::RightToe5Middle,
         static_cast<int>(CharacterBoneId::RightToe5Proximal),
         {-0.121f, 0.022f, 0.052f}, toeMiddle},
        {CharacterBoneId::RightToe5Distal,
         static_cast<int>(CharacterBoneId::RightToe5Middle),
         {-0.121f, 0.020f, 0.061f}, toeDistal},
    };
    static_assert(sizeof(table) / sizeof(table[0]) == kCharacterBoneCount,
                  "Skeleton rest table must cover every CharacterBoneId");

    std::array<glm::vec3, kCharacterBoneCount> worldRest{};
    for (const RestBone& entry : table) {
        const size_t index = static_cast<size_t>(entry.id);
        const glm::vec3 parentPos = entry.parentEnum >= 0
            ? worldRest[static_cast<size_t>(entry.parentEnum)]
            : glm::vec3(0.0f);
        addBoneAt(entry.id, entry.parentEnum, entry.worldRest, parentPos,
                  entry.joint);
        worldRest[index] = entry.worldRest;
    }
}

void CharacterSkeleton::addBoneAt(CharacterBoneId id, int parent,
                                  const glm::vec3& restWorldPosition,
                                  const glm::vec3& parentRestWorldPosition,
                                  const JointConstraint& joint) {
    SkeletonBone bone;
    bone.id = id;
    bone.parent = parent;
    bone.restLocalTranslation = restWorldPosition - parentRestWorldPosition;
    bone.restLocalRotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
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

bool CharacterSkeleton::setJointConstraint(CharacterBoneId id,
                                            const JointConstraint& joint) {
    for (SkeletonBone& boneDef : bones_) {
        if (boneDef.id != id) continue;
        boneDef.joint = joint;
        boneDef.joint.sanitize();
        return true;
    }
    return false;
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
            const glm::quat restRot = glm::normalize(boneDef.restLocalRotation);
            const glm::quat poseRot = glm::normalize(pose.localRotations[index]);
            local = glm::translate(glm::mat4(1.0f),
                                   boneDef.restLocalTranslation +
                                       pose.localOffsets[index]) *
                    glm::mat4_cast(restRot * poseRot);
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

std::array<glm::mat4, kCharacterBoneCount> CharacterSkeleton::restWorld() const {
    SkeletonPose rest;
    return evaluateWorld(rest);
}

glm::vec3 CharacterSkeleton::boneWorldPosition(
    const std::array<glm::mat4, kCharacterBoneCount>& world,
    CharacterBoneId id) const {
    const size_t index = static_cast<size_t>(id);
    if (index >= kCharacterBoneCount) return glm::vec3(0.0f);
    return glm::vec3(world[index][3]);
}

glm::vec3 CharacterSkeleton::boneRestWorldPosition(CharacterBoneId id) const {
    const size_t index = static_cast<size_t>(id);
    if (index >= kCharacterBoneCount) return glm::vec3(0.0f);
    const auto world = restWorld();
    return glm::vec3(world[index][3]);
}
