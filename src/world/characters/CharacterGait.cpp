#include "src/world/characters/CharacterGait.hpp"

#include "src/core/character/CharacterRegion.hpp"

#include <algorithm>
#include <cmath>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

namespace {

glm::quat qRotX(float angle) {
    return glm::angleAxis(angle, glm::vec3(1.0f, 0.0f, 0.0f));
}

glm::quat qRotY(float angle) {
    return glm::angleAxis(angle, glm::vec3(0.0f, 1.0f, 0.0f));
}

glm::quat qRotZ(float angle) {
    return glm::angleAxis(angle, glm::vec3(0.0f, 0.0f, 1.0f));
}

float smooth01(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float wrap01(float value) {
    float r = std::fmod(value, 1.0f);
    if (r < 0.0f) r += 1.0f;
    return r;
}

float ellipsoidLowestY(const glm::vec3& center, const glm::vec3& radii,
                       float theta) {
    const float c = std::cos(theta);
    const float s = std::sin(theta);
    const float cy = center.y * c - center.z * s;
    const float ry = std::sqrt((radii.y * c) * (radii.y * c) +
                               (radii.z * s) * (radii.z * s));
    return cy - ry;
}

float footPitchAt(float legPhase, const CharacterGaitParameters& p) {
    const float stance = p.stanceFraction;
    if (legPhase < stance) {
        if (legPhase < 0.10f) {
            const float u = smooth01(legPhase / 0.10f);
            return p.heelStrikePitch * (1.0f - u);
        }
        if (legPhase < 0.45f) return 0.0f;
        const float u = smooth01((legPhase - 0.45f) / (stance - 0.45f));
        return p.toeOffPitch * u;
    }
    const float u = smooth01((legPhase - stance) / (1.0f - stance));
    return p.toeOffPitch + (p.heelStrikePitch - p.toeOffPitch) * u;
}

float armAngleShift(float cycleAngle, float offsetPhase) {
    return cycleAngle + glm::two_pi<float>() * offsetPhase;
}


void applyFingerCurl(SkeletonPose& pose, bool left, float curlBase,
                     float curlSwing, float phaseSign) {
    const CharacterBoneId thumbP = left ? CharacterBoneId::LeftThumbProximal
                                        : CharacterBoneId::RightThumbProximal;
    const CharacterBoneId thumbD = left ? CharacterBoneId::LeftThumbDistal
                                        : CharacterBoneId::RightThumbDistal;
    const CharacterBoneId prox[4] = {
        left ? CharacterBoneId::LeftIndexProximal
             : CharacterBoneId::RightIndexProximal,
        left ? CharacterBoneId::LeftMiddleProximal
             : CharacterBoneId::RightMiddleProximal,
        left ? CharacterBoneId::LeftRingProximal
             : CharacterBoneId::RightRingProximal,
        left ? CharacterBoneId::LeftLittleProximal
             : CharacterBoneId::RightLittleProximal};
    const CharacterBoneId mid[4] = {
        left ? CharacterBoneId::LeftIndexMiddle
             : CharacterBoneId::RightIndexMiddle,
        left ? CharacterBoneId::LeftMiddleMiddle
             : CharacterBoneId::RightMiddleMiddle,
        left ? CharacterBoneId::LeftRingMiddle
             : CharacterBoneId::RightRingMiddle,
        left ? CharacterBoneId::LeftLittleMiddle
             : CharacterBoneId::RightLittleMiddle};
    const CharacterBoneId dist[4] = {
        left ? CharacterBoneId::LeftIndexDistal
             : CharacterBoneId::RightIndexDistal,
        left ? CharacterBoneId::LeftMiddleDistal
             : CharacterBoneId::RightMiddleDistal,
        left ? CharacterBoneId::LeftRingDistal
             : CharacterBoneId::RightRingDistal,
        left ? CharacterBoneId::LeftLittleDistal
             : CharacterBoneId::RightLittleDistal};
    const float curl = curlBase + curlSwing * phaseSign;
    auto setCurl = [&](CharacterBoneId bone, float amount) {
        pose.localRotations[static_cast<size_t>(bone)] =
            qRotX(-std::clamp(amount, 0.0f, 1.45f));
    };
    setCurl(thumbP, curl * 0.65f);
    setCurl(thumbD, curl * 0.45f);
    for (int i = 0; i < 4; ++i) {
        const float factor = 0.85f + 0.10f * static_cast<float>(i);
        setCurl(prox[i], curl * 0.75f * factor);
        setCurl(mid[i], curl * 0.95f * factor);
        setCurl(dist[i], curl * 0.65f * factor);
    }
}

void applyToeFlexion(SkeletonPose& pose, bool left, float extensionRad) {
    auto setToe = [&](CharacterBoneId bone, float factor) {
        pose.localRotations[static_cast<size_t>(bone)] =
            qRotX(extensionRad * factor);
    };
    if (left) {
        setToe(CharacterBoneId::LeftHalluxProximal, 0.85f);
        setToe(CharacterBoneId::LeftHalluxDistal, 0.65f);
        for (int toe = 0; toe < 4; ++toe) {
            const CharacterBoneId prox[4] = {
                CharacterBoneId::LeftToe2Proximal,
                CharacterBoneId::LeftToe3Proximal,
                CharacterBoneId::LeftToe4Proximal,
                CharacterBoneId::LeftToe5Proximal};
            const CharacterBoneId mid[4] = {
                CharacterBoneId::LeftToe2Middle,
                CharacterBoneId::LeftToe3Middle,
                CharacterBoneId::LeftToe4Middle,
                CharacterBoneId::LeftToe5Middle};
            const CharacterBoneId dist[4] = {
                CharacterBoneId::LeftToe2Distal,
                CharacterBoneId::LeftToe3Distal,
                CharacterBoneId::LeftToe4Distal,
                CharacterBoneId::LeftToe5Distal};
            setToe(prox[toe], 0.80f);
            setToe(mid[toe], 0.70f);
            setToe(dist[toe], 0.55f);
        }
    } else {
        setToe(CharacterBoneId::RightHalluxProximal, 0.85f);
        setToe(CharacterBoneId::RightHalluxDistal, 0.65f);
        for (int toe = 0; toe < 4; ++toe) {
            const CharacterBoneId prox[4] = {
                CharacterBoneId::RightToe2Proximal,
                CharacterBoneId::RightToe3Proximal,
                CharacterBoneId::RightToe4Proximal,
                CharacterBoneId::RightToe5Proximal};
            const CharacterBoneId mid[4] = {
                CharacterBoneId::RightToe2Middle,
                CharacterBoneId::RightToe3Middle,
                CharacterBoneId::RightToe4Middle,
                CharacterBoneId::RightToe5Middle};
            const CharacterBoneId dist[4] = {
                CharacterBoneId::RightToe2Distal,
                CharacterBoneId::RightToe3Distal,
                CharacterBoneId::RightToe4Distal,
                CharacterBoneId::RightToe5Distal};
            setToe(prox[toe], 0.80f);
            setToe(mid[toe], 0.70f);
            setToe(dist[toe], 0.55f);
        }
    }
}

}  // namespace

float CharacterGait::footSoleClearance(float footPitchRadians) {
    // Matches the shared "foot" geometry template sole geometry:
    // forefoot ellipsoid center (0,-0.04,0.035) radii (0.05,0.04,0.115),
    // heel ellipsoid center (0,-0.03,-0.035) radii (0.052,0.05,0.055).
    // Positive footPitchRadians means toes up; world foot rotation is Rx(-pitch).
    const float theta = -footPitchRadians;
    const float fore = ellipsoidLowestY({0.0f, -0.040f, 0.035f},
                                        {0.050f, 0.040f, 0.115f}, theta);
    const float heel = ellipsoidLowestY({0.0f, -0.030f, -0.035f},
                                        {0.052f, 0.050f, 0.055f}, theta);
    return -std::min(fore, heel);
}

bool CharacterGait::evaluate(const CharacterSkeleton& skeleton,
                             const CharacterGaitParameters& params,
                             float timeSeconds,
                             SkeletonPose& outPose,
                             GaitSample* outSample) {
    if (!params.valid()) return false;
    const float T = params.cycleSeconds;
    const float v = params.speed;
    const float g = wrap01(timeSeconds / T);
    const float twoPi = glm::two_pi<float>();
    const float cycleAngle = twoPi * g;
    const float c = std::cos(cycleAngle);
    const float s = std::sin(cycleAngle);

    SkeletonPose pose;
    const float rootZ = params.startZ + v * timeSeconds;
    pose.rootPosition = glm::vec3(params.pelvisSway * s, 0.0f, rootZ);
    pose.rootRotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    pose.localOffsets[static_cast<size_t>(CharacterBoneId::Pelvis)] =
        glm::vec3(0.0f,
                  params.pelvisBaseOffset -
                      params.pelvisBob * std::cos(2.0f * cycleAngle),
                  0.0f);

    pose.localRotations[static_cast<size_t>(CharacterBoneId::Pelvis)] =
        glm::normalize(qRotY(params.pelvisYaw * c) * qRotX(0.015f) *
                       qRotZ(params.pelvisRoll * s));
    pose.localRotations[static_cast<size_t>(CharacterBoneId::Spine)] =
        glm::normalize(qRotY(-params.spineCounterYaw * c) *
                       qRotX(params.spineLean * 0.60f) * qRotZ(-0.010f * s));
    pose.localRotations[static_cast<size_t>(CharacterBoneId::Chest)] =
        glm::normalize(qRotY(-params.chestCounterYaw * c) *
                       qRotX(params.spineLean * 0.40f) * qRotZ(-0.015f * s));

    const float torsoYaw =
        params.pelvisYaw - params.spineCounterYaw - params.chestCounterYaw;
    const float stabilize = std::clamp(params.headStabilization, 0.0f, 1.0f);
    pose.localRotations[static_cast<size_t>(CharacterBoneId::Neck)] =
        glm::normalize(qRotY(-torsoYaw * 0.65f * stabilize * c) *
                       qRotX(-params.spineLean * 0.65f * stabilize) *
                       qRotZ(0.010f * s));
    pose.localRotations[static_cast<size_t>(CharacterBoneId::Head)] =
        glm::normalize(qRotY(-torsoYaw * 0.35f * stabilize * c) *
                       qRotX(-params.spineLean * 0.35f * stabilize) *
                       qRotZ(0.008f * s));

    GaitSample sample;
    sample.timeSeconds = timeSeconds;
    sample.cyclePhase = g;
    sample.rootZ = rootZ;

    const auto prefixWorld = skeleton.evaluateWorld(pose);
    const auto prefixRotations = skeleton.evaluateWorldRotations(pose);

    const float stance = params.stanceFraction;
    const float reach = 0.5f * v * T * stance;
    const glm::vec3 restDown(0.0f, -1.0f, 0.0f);

    struct LegSpec {
        CharacterRegion region;
        CharacterBoneId hip;
        CharacterBoneId knee;
        CharacterBoneId ankle;
        float phaseOffset;
        float sideSign;
        float phase;
        bool stance;
        bool contact;
        float plantZ;
        float pitch;
        float soleClearance;
        glm::vec3 ankleTarget;
    };
    LegSpec legs[2] = {
        {CharacterRegion::LeftThigh, CharacterBoneId::LeftHip,
         CharacterBoneId::LeftKnee, CharacterBoneId::LeftAnkle, 0.0f, 1.0f,
         0.0f, false, false, 0.0f, 0.0f, 0.0f, glm::vec3(0.0f)},
        {CharacterRegion::RightThigh, CharacterBoneId::RightHip,
         CharacterBoneId::RightKnee, CharacterBoneId::RightAnkle, 0.5f, -1.0f,
         0.0f, false, false, 0.0f, 0.0f, 0.0f, glm::vec3(0.0f)},
    };

    for (LegSpec& leg : legs) {
        leg.phase = wrap01(g + leg.phaseOffset);
        leg.stance = leg.phase < stance;
        leg.contact = leg.stance;
        leg.pitch = footPitchAt(leg.phase, params);
        const float clearance = footSoleClearance(leg.pitch);
        float lift = 0.0f;
        float footZ = 0.0f;
        if (leg.stance) {
            leg.plantZ = rootZ - v * T * leg.phase + reach;
            footZ = leg.plantZ;
        } else {
            const float oldPlant = rootZ - v * T * leg.phase + reach;
            const float nextPlant = rootZ + v * T * (1.0f - leg.phase) + reach;
            const float u = (leg.phase - stance) / (1.0f - stance);
            footZ = oldPlant + (nextPlant - oldPlant) * smooth01(u);
            lift = params.footLift * std::sin(glm::pi<float>() * u);
            leg.plantZ = oldPlant;
        }
        // Keep the lowest sole point on the ground during stance and add the
        // swing arc; a small 1.5 mm margin avoids visible contact penetration.
        const float ankleY = clearance + lift + 0.0015f;
        leg.soleClearance = lift;
        leg.ankleTarget = glm::vec3(leg.sideSign * params.stanceWidth,
                                    ankleY, footZ);
    }

    for (LegSpec& leg : legs) {
        const SkeletonBone* hipBone = skeleton.bone(leg.hip);
        const SkeletonBone* kneeBone = skeleton.bone(leg.knee);
        const SkeletonBone* ankleBone = skeleton.bone(leg.ankle);
        if (!hipBone || !kneeBone || !ankleBone) return false;
        const float L1 = glm::length(kneeBone->restLocalTranslation);
        const float L2 = glm::length(ankleBone->restLocalTranslation);
        const glm::vec3 hipPos =
            skeleton.boneWorldPosition(prefixWorld, leg.hip);
        const glm::quat qParent =
            prefixRotations[static_cast<size_t>(CharacterBoneId::Pelvis)];
        glm::vec3 target = leg.ankleTarget;
        glm::vec3 delta = target - hipPos;
        float dist = glm::length(delta);
        const float minDist = std::abs(L1 - L2) + 0.005f;
        const float maxDist = (L1 + L2) * 0.995f;
        if (dist < 1.0e-6f) {
            delta = glm::vec3(0.0f, -1.0f, 0.0f);
            dist = 1.0f;
        }
        const float clamped = std::clamp(dist, minDist, maxDist);
        if (std::abs(clamped - dist) > 1.0e-6f) {
            target = hipPos + delta * (clamped / dist);
            delta = target - hipPos;
            dist = clamped;
        }
        const glm::vec3 dir = delta / dist;
        const float a = (L1 * L1 - L2 * L2 + dist * dist) / (2.0f * dist);
        const float h = std::sqrt(std::max(0.0f, L1 * L1 - a * a));
        const glm::vec3 forward(0.0f, 0.0f, 1.0f);
        glm::vec3 bend = forward - dir * glm::dot(forward, dir);
        float bendLen = glm::length(bend);
        if (bendLen < 1.0e-5f) {
            bend = glm::vec3(0.0f, 0.0f, 1.0f);
            bendLen = 1.0f;
        }
        bend /= bendLen;
        const glm::vec3 kneePos = hipPos + dir * a + bend * h;
        const glm::vec3 thighDir = glm::normalize(kneePos - hipPos);
        const glm::vec3 shinDir = glm::normalize(target - kneePos);
        const glm::quat qThigh = glm::rotation(restDown, thighDir);
        const glm::quat qShin = glm::rotation(restDown, shinDir);
        const glm::quat qFootWorld = qRotX(-leg.pitch);
        pose.localRotations[static_cast<size_t>(leg.hip)] =
            glm::normalize(glm::inverse(qParent) * qThigh);
        pose.localRotations[static_cast<size_t>(leg.knee)] =
            glm::normalize(glm::inverse(qThigh) * qShin);
        pose.localRotations[static_cast<size_t>(leg.ankle)] =
            glm::normalize(glm::inverse(qShin) * qFootWorld);
        leg.ankleTarget = target;
    }

    auto setArm = [&](float phaseOffset, CharacterBoneId shoulder,
                      CharacterBoneId elbow, CharacterBoneId wrist,
                      float sideSign) {
        const float armAngle = twoPi * (g + phaseOffset);
        const float forwardness = -std::cos(armAngle); // +1 = arm forward
        const float shoulderX = -params.armSwing * forwardness;
        const float shoulderZ = sideSign * params.armAbduction;
        const float elbowFlex =
            params.elbowBaseFlex +
            params.elbowSwingFlex * (0.5f + 0.5f * forwardness);
        const float twist = 0.09f * std::sin(armAngle + 0.6f);
        const float wristX = params.wristSwing * std::sin(armAngle + 0.35f);
        pose.localRotations[static_cast<size_t>(shoulder)] =
            glm::normalize(qRotZ(shoulderZ) * qRotX(shoulderX));
        pose.localRotations[static_cast<size_t>(elbow)] =
            qRotX(-elbowFlex);
        pose.localRotations[static_cast<size_t>(wrist)] =
            glm::normalize(qRotX(wristX) * qRotY(twist));
    };
    setArm(0.0f, CharacterBoneId::LeftShoulder,
           CharacterBoneId::LeftElbow, CharacterBoneId::LeftWrist, 1.0f);
    setArm(0.5f, CharacterBoneId::RightShoulder,
           CharacterBoneId::RightElbow, CharacterBoneId::RightWrist, -1.0f);

    // Extended realistic phases: spine detail segments, fingers, toes and
    // weight-transfer/activation diagnostics. Primary bones above are kept
    // bit-identical to the legacy gait contract.
    const float leftArmForward = -std::cos(cycleAngle);
    const float rightArmForward = -std::cos(armAngleShift(cycleAngle, 0.5f));
    const float leftFingerCurl = 0.24f + 0.10f * std::max(0.0f, leftArmForward);
    const float rightFingerCurl = 0.24f + 0.10f * std::max(0.0f, rightArmForward);
    applyFingerCurl(pose, true, leftFingerCurl, 0.05f,
                    std::sin(cycleAngle + 0.4f));
    applyFingerCurl(pose, false, rightFingerCurl, 0.05f,
                    std::sin(cycleAngle + 0.4f + glm::pi<float>()));

    struct ToeState {
        float extension = 0.0f;
        float heelStrike = 0.0f;
        float toeOff = 0.0f;
    };
    ToeState toeStates[2];
    for (int li = 0; li < 2; ++li) {
        const LegSpec& leg = legs[li];
        const float stance = params.stanceFraction;
        float toeOffFactor = 0.0f;
        float heelStrikeFactor = 0.0f;
        if (leg.phase < stance) {
            if (leg.phase < 0.12f) {
                heelStrikeFactor = 1.0f - smooth01(leg.phase / 0.12f);
            }
            if (leg.phase > 0.40f) {
                toeOffFactor = smooth01((leg.phase - 0.40f) /
                                        (stance - 0.40f));
            }
        } else {
            const float u = (leg.phase - stance) / (1.0f - stance);
            toeOffFactor = 1.0f - smooth01(u * 2.2f);
            heelStrikeFactor = smooth01((u - 0.82f) / 0.18f) * 0.4f;
        }
        toeStates[li].toeOff = std::clamp(toeOffFactor, 0.0f, 1.0f);
        toeStates[li].heelStrike = std::clamp(heelStrikeFactor, 0.0f, 1.0f);
        // Toes extend (negative local X) mainly during push-off; relax during
        // swing. Also add a small lift curl when the foot is off the ground.
        const float swingLift = leg.stance ? 0.0f : 0.05f;
        toeStates[li].extension = -0.34f * toeStates[li].toeOff -
                                  0.08f * toeStates[li].heelStrike +
                                  swingLift;
        applyToeFlexion(pose, li == 0, toeStates[li].extension);
    }
    // Detail vertebral segments articulate slightly with torso counter-motion.
    for (CharacterBoneId b : {CharacterBoneId::Lumbar1,
                              CharacterBoneId::Lumbar2,
                              CharacterBoneId::Lumbar3}) {
        pose.localRotations[static_cast<size_t>(b)] = qRotX(
            params.spineLean * 0.10f) * qRotY(-params.spineCounterYaw * 0.15f * c);
    }
    for (CharacterBoneId b : {CharacterBoneId::Thoracic1,
                              CharacterBoneId::Thoracic2,
                              CharacterBoneId::Thoracic3}) {
        pose.localRotations[static_cast<size_t>(b)] = qRotX(
            params.spineLean * 0.08f) * qRotY(-params.chestCounterYaw * 0.12f * c);
    }
    for (CharacterBoneId b : {CharacterBoneId::Cervical1,
                              CharacterBoneId::Cervical2,
                              CharacterBoneId::Cervical3}) {
        pose.localRotations[static_cast<size_t>(b)] = qRotY(
            -torsoYaw * 0.12f * stabilize * c) *
            qRotX(-params.spineLean * 0.10f * stabilize);
    }
    // Clavicles and scapulae subtly follow arm swing and shoulder stability.
    const float leftSwing = -leftArmForward * params.armSwing;
    const float rightSwing = -rightArmForward * params.armSwing;
    pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftClavicle)] =
        qRotY(0.06f * leftSwing) * qRotX(0.04f * leftSwing);
    pose.localRotations[static_cast<size_t>(CharacterBoneId::RightClavicle)] =
        qRotY(0.06f * rightSwing) * qRotX(0.04f * rightSwing);
    pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftScapula)] =
        qRotZ(0.04f * leftSwing);
    pose.localRotations[static_cast<size_t>(CharacterBoneId::RightScapula)] =
        qRotZ(-0.04f * rightSwing);

    skeleton.clampPose(pose);
    outPose = pose;

    sample.leftStance = legs[0].stance;
    sample.leftFootContact = legs[0].contact;
    sample.rightStance = legs[1].stance;
    sample.rightFootContact = legs[1].contact;
    sample.leftFootPlantZ = legs[0].plantZ;
    sample.rightFootPlantZ = legs[1].plantZ;
    sample.leftAnkleTarget = legs[0].ankleTarget;
    sample.rightAnkleTarget = legs[1].ankleTarget;
    sample.leftSoleClearance = legs[0].soleClearance;
    sample.rightSoleClearance = legs[1].soleClearance;
    sample.leftFootPitch = legs[0].pitch;
    sample.rightFootPitch = legs[1].pitch;
    sample.lateralWeightTransfer = params.pelvisSway * s;
    sample.leftHeelStrike = toeStates[0].heelStrike;
    sample.rightHeelStrike = toeStates[1].heelStrike;
    sample.leftToeOff = toeStates[0].toeOff;
    sample.rightToeOff = toeStates[1].toeOff;
    sample.leftToeFlexion = toeStates[0].extension;
    sample.rightToeFlexion = toeStates[1].extension;
    sample.leftFingerCurl = leftFingerCurl;
    sample.rightFingerCurl = rightFingerCurl;
    auto activationFromPhase = [&](const LegSpec& leg, float kneeFlexRad,
                                   float armForward) {
        const float stance = params.stanceFraction;
        const float swingPhase = leg.phase >= stance
            ? (leg.phase - stance) / (1.0f - stance) : 0.0f;
        const float loading = leg.stance
            ? (leg.phase < 0.15f ? 1.0f - leg.phase / 0.15f : 0.15f)
            : 0.0f;
        const float pushOff = leg.stance
            ? smooth01((leg.phase - 0.35f) / (stance - 0.35f)) : 0.0f;
        float quad = 0.12f + 0.55f * std::abs(kneeFlexRad) / 2.0f +
                     0.28f * loading + 0.25f * std::sin(
                         glm::pi<float>() * std::clamp(swingPhase, 0.0f, 1.0f));
        float ham = 0.10f + 0.45f * std::abs(kneeFlexRad) / 2.0f +
                    0.22f * pushOff;
        float calf = 0.10f + 0.65f * pushOff + 0.18f * loading;
        float glute = 0.10f + 0.42f * loading + 0.20f * pushOff;
        float deltoid = 0.12f + 0.35f * std::max(0.0f, armForward) +
                        0.18f * std::abs(armForward);
        return std::array<float, 5>{
            std::clamp(quad, 0.0f, 1.0f), std::clamp(ham, 0.0f, 1.0f),
            std::clamp(calf, 0.0f, 1.0f), std::clamp(glute, 0.0f, 1.0f),
            std::clamp(deltoid, 0.0f, 1.0f)};
    };
    const float leftKneeFlex = glm::eulerAngles(
        pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftKnee)]).x;
    const float rightKneeFlex = glm::eulerAngles(
        pose.localRotations[static_cast<size_t>(CharacterBoneId::RightKnee)]).x;
    const auto actL = activationFromPhase(legs[0], leftKneeFlex, leftArmForward);
    const auto actR = activationFromPhase(legs[1], rightKneeFlex, rightArmForward);
    sample.leftQuadricepsActivation = actL[0];
    sample.leftHamstringActivation = actL[1];
    sample.leftCalfActivation = actL[2];
    sample.leftGluteActivation = actL[3];
    sample.leftDeltoidActivation = actL[4];
    sample.rightQuadricepsActivation = actR[0];
    sample.rightHamstringActivation = actR[1];
    sample.rightCalfActivation = actR[2];
    sample.rightGluteActivation = actR[3];
    sample.rightDeltoidActivation = actR[4];
    sample.coreActivation = std::clamp(
        0.12f + std::abs(params.pelvisYaw) * 0.8f * std::abs(c) +
        std::abs(params.chestCounterYaw) * 0.7f * std::abs(c) +
        std::abs(params.spineLean) * 1.2f, 0.0f, 1.0f);
    if (outSample) *outSample = sample;
    return true;
}
