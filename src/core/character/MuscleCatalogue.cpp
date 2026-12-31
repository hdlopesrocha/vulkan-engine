#include "src/core/character/MuscleCatalogue.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_inverse.hpp>

#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterPelvicGirdleLandmarks.hpp"
#include "src/core/character/CharacterShoulderGirdleLandmarks.hpp"
#include "src/core/character/CharacterUpperLimbLandmarks.hpp"
#include "src/core/character/CharacterLowerLimbLandmarks.hpp"

namespace {

enum class ProfileKind { Fusiform, Strap, Convergent, Pennate, Sphincter, LongStrap };

MuscleArchitecture architectureForProfile(ProfileKind kind) {
    switch (kind) {
        case ProfileKind::Fusiform: return MuscleArchitecture::Fusiform;
        case ProfileKind::Strap: return MuscleArchitecture::ParallelStrap;
        case ProfileKind::Convergent: return MuscleArchitecture::Convergent;
        case ProfileKind::Pennate: return MuscleArchitecture::Bipennate;
        case ProfileKind::Sphincter: return MuscleArchitecture::Sphincter;
        case ProfileKind::LongStrap: return MuscleArchitecture::ParallelStrap;
    }
    return MuscleArchitecture::Fusiform;
}

const std::vector<float>& profileFor(ProfileKind kind) {
    static const std::vector<float> kFusiform = {0.35f, 0.78f, 1.0f, 0.80f, 0.38f};
    static const std::vector<float> kStrap = {0.62f, 0.92f, 1.0f, 0.92f, 0.68f};
    static const std::vector<float> kConvergent = {0.32f, 0.68f, 1.0f, 0.86f, 0.46f};
    static const std::vector<float> kPennate = {0.55f, 0.85f, 1.05f, 0.92f, 0.62f};
    static const std::vector<float> kSphincter = {0.70f, 0.95f, 1.0f, 0.95f, 0.70f};
    static const std::vector<float> kLongStrap = {0.70f, 0.82f, 0.90f, 0.82f, 0.70f};
    switch (kind) {
        case ProfileKind::Fusiform: return kFusiform;
        case ProfileKind::Strap: return kStrap;
        case ProfileKind::Convergent: return kConvergent;
        case ProfileKind::Pennate: return kPennate;
        case ProfileKind::Sphincter: return kSphincter;
        case ProfileKind::LongStrap: return kLongStrap;
    }
    return kFusiform;
}

CharacterRegion mirrorRegion(CharacterRegion region) {
    switch (region) {
        case CharacterRegion::LeftUpperArm: return CharacterRegion::RightUpperArm;
        case CharacterRegion::LeftForearm: return CharacterRegion::RightForearm;
        case CharacterRegion::LeftHand: return CharacterRegion::RightHand;
        case CharacterRegion::LeftThigh: return CharacterRegion::RightThigh;
        case CharacterRegion::LeftLowerLeg: return CharacterRegion::RightLowerLeg;
        case CharacterRegion::LeftFoot: return CharacterRegion::RightFoot;
        case CharacterRegion::LeftThumb: return CharacterRegion::RightThumb;
        case CharacterRegion::LeftIndexFinger:
            return CharacterRegion::RightIndexFinger;
        case CharacterRegion::LeftMiddleFinger:
            return CharacterRegion::RightMiddleFinger;
        case CharacterRegion::LeftRingFinger:
            return CharacterRegion::RightRingFinger;
        case CharacterRegion::LeftLittleFinger:
            return CharacterRegion::RightLittleFinger;
        case CharacterRegion::LeftEye: return CharacterRegion::RightEye;
        case CharacterRegion::LeftEar: return CharacterRegion::RightEar;
        case CharacterRegion::LeftFootToes:
            return CharacterRegion::RightFootToes;
        default: return region;
    }
}

CharacterBoneId mirrorBone(CharacterBoneId bone) {
    switch (bone) {
        case CharacterBoneId::LeftShoulder: return CharacterBoneId::RightShoulder;
        case CharacterBoneId::LeftElbow: return CharacterBoneId::RightElbow;
        case CharacterBoneId::LeftWrist: return CharacterBoneId::RightWrist;
        case CharacterBoneId::LeftHip: return CharacterBoneId::RightHip;
        case CharacterBoneId::LeftKnee: return CharacterBoneId::RightKnee;
        case CharacterBoneId::LeftAnkle: return CharacterBoneId::RightAnkle;
        case CharacterBoneId::LeftRibsUpper: return CharacterBoneId::RightRibsUpper;
        case CharacterBoneId::LeftRibsLower: return CharacterBoneId::RightRibsLower;
        case CharacterBoneId::LeftClavicle: return CharacterBoneId::RightClavicle;
        case CharacterBoneId::LeftScapula: return CharacterBoneId::RightScapula;
        case CharacterBoneId::LeftHumerus: return CharacterBoneId::RightHumerus;
        case CharacterBoneId::LeftRadius: return CharacterBoneId::RightRadius;
        case CharacterBoneId::LeftUlna: return CharacterBoneId::RightUlna;
        case CharacterBoneId::LeftCarpals: return CharacterBoneId::RightCarpals;
        case CharacterBoneId::LeftMetacarpal1: return CharacterBoneId::RightMetacarpal1;
        case CharacterBoneId::LeftMetacarpal2: return CharacterBoneId::RightMetacarpal2;
        case CharacterBoneId::LeftMetacarpal3: return CharacterBoneId::RightMetacarpal3;
        case CharacterBoneId::LeftMetacarpal4: return CharacterBoneId::RightMetacarpal4;
        case CharacterBoneId::LeftMetacarpal5: return CharacterBoneId::RightMetacarpal5;
        case CharacterBoneId::LeftThumbProximal: return CharacterBoneId::RightThumbProximal;
        case CharacterBoneId::LeftThumbDistal: return CharacterBoneId::RightThumbDistal;
        case CharacterBoneId::LeftIndexProximal: return CharacterBoneId::RightIndexProximal;
        case CharacterBoneId::LeftIndexMiddle: return CharacterBoneId::RightIndexMiddle;
        case CharacterBoneId::LeftIndexDistal: return CharacterBoneId::RightIndexDistal;
        case CharacterBoneId::LeftMiddleProximal: return CharacterBoneId::RightMiddleProximal;
        case CharacterBoneId::LeftMiddleMiddle: return CharacterBoneId::RightMiddleMiddle;
        case CharacterBoneId::LeftMiddleDistal: return CharacterBoneId::RightMiddleDistal;
        case CharacterBoneId::LeftRingProximal: return CharacterBoneId::RightRingProximal;
        case CharacterBoneId::LeftRingMiddle: return CharacterBoneId::RightRingMiddle;
        case CharacterBoneId::LeftRingDistal: return CharacterBoneId::RightRingDistal;
        case CharacterBoneId::LeftLittleProximal: return CharacterBoneId::RightLittleProximal;
        case CharacterBoneId::LeftLittleMiddle: return CharacterBoneId::RightLittleMiddle;
        case CharacterBoneId::LeftLittleDistal: return CharacterBoneId::RightLittleDistal;
        case CharacterBoneId::LeftFemur: return CharacterBoneId::RightFemur;
        case CharacterBoneId::LeftPatella: return CharacterBoneId::RightPatella;
        case CharacterBoneId::LeftTibia: return CharacterBoneId::RightTibia;
        case CharacterBoneId::LeftFibula: return CharacterBoneId::RightFibula;
        case CharacterBoneId::LeftTarsals: return CharacterBoneId::RightTarsals;
        case CharacterBoneId::LeftMetatarsal1: return CharacterBoneId::RightMetatarsal1;
        case CharacterBoneId::LeftMetatarsal2: return CharacterBoneId::RightMetatarsal2;
        case CharacterBoneId::LeftMetatarsal3: return CharacterBoneId::RightMetatarsal3;
        case CharacterBoneId::LeftMetatarsal4: return CharacterBoneId::RightMetatarsal4;
        case CharacterBoneId::LeftMetatarsal5: return CharacterBoneId::RightMetatarsal5;
        case CharacterBoneId::LeftHalluxProximal: return CharacterBoneId::RightHalluxProximal;
        case CharacterBoneId::LeftHalluxDistal: return CharacterBoneId::RightHalluxDistal;
        case CharacterBoneId::LeftToe2Proximal: return CharacterBoneId::RightToe2Proximal;
        case CharacterBoneId::LeftToe2Middle: return CharacterBoneId::RightToe2Middle;
        case CharacterBoneId::LeftToe2Distal: return CharacterBoneId::RightToe2Distal;
        case CharacterBoneId::LeftToe3Proximal: return CharacterBoneId::RightToe3Proximal;
        case CharacterBoneId::LeftToe3Middle: return CharacterBoneId::RightToe3Middle;
        case CharacterBoneId::LeftToe3Distal: return CharacterBoneId::RightToe3Distal;
        case CharacterBoneId::LeftToe4Proximal: return CharacterBoneId::RightToe4Proximal;
        case CharacterBoneId::LeftToe4Middle: return CharacterBoneId::RightToe4Middle;
        case CharacterBoneId::LeftToe4Distal: return CharacterBoneId::RightToe4Distal;
        case CharacterBoneId::LeftToe5Proximal: return CharacterBoneId::RightToe5Proximal;
        case CharacterBoneId::LeftToe5Middle: return CharacterBoneId::RightToe5Middle;
        case CharacterBoneId::LeftToe5Distal: return CharacterBoneId::RightToe5Distal;
        case CharacterBoneId::LeftIlium: return CharacterBoneId::RightIlium;
        case CharacterBoneId::RightIlium: return CharacterBoneId::LeftIlium;
        case CharacterBoneId::LeftIschium: return CharacterBoneId::RightIschium;
        case CharacterBoneId::RightIschium: return CharacterBoneId::LeftIschium;
        case CharacterBoneId::LeftPubis: return CharacterBoneId::RightPubis;
        case CharacterBoneId::RightPubis: return CharacterBoneId::LeftPubis;
        case CharacterBoneId::LeftZygomatic: return CharacterBoneId::RightZygomatic;
        case CharacterBoneId::LeftMaxilla: return CharacterBoneId::RightMaxilla;
        case CharacterBoneId::LeftNasal: return CharacterBoneId::RightNasal;
        case CharacterBoneId::LeftLacrimal: return CharacterBoneId::RightLacrimal;
        case CharacterBoneId::LeftPalatine: return CharacterBoneId::RightPalatine;
        case CharacterBoneId::LeftInferiorNasalConcha:
            return CharacterBoneId::RightInferiorNasalConcha;
        case CharacterBoneId::LeftTemporal: return CharacterBoneId::RightTemporal;
        case CharacterBoneId::LeftParietal: return CharacterBoneId::RightParietal;
        case CharacterBoneId::LeftRib1: return CharacterBoneId::RightRib1;
        case CharacterBoneId::LeftRib2: return CharacterBoneId::RightRib2;
        case CharacterBoneId::LeftRib3: return CharacterBoneId::RightRib3;
        case CharacterBoneId::LeftRib4: return CharacterBoneId::RightRib4;
        case CharacterBoneId::LeftRib5: return CharacterBoneId::RightRib5;
        case CharacterBoneId::LeftRib6: return CharacterBoneId::RightRib6;
        case CharacterBoneId::LeftRib7: return CharacterBoneId::RightRib7;
        case CharacterBoneId::LeftRib8: return CharacterBoneId::RightRib8;
        case CharacterBoneId::LeftRib9: return CharacterBoneId::RightRib9;
        case CharacterBoneId::LeftRib10: return CharacterBoneId::RightRib10;
        case CharacterBoneId::LeftRib11: return CharacterBoneId::RightRib11;
        case CharacterBoneId::LeftRib12: return CharacterBoneId::RightRib12;
        case CharacterBoneId::RightRib1: return CharacterBoneId::LeftRib1;
        case CharacterBoneId::RightRib2: return CharacterBoneId::LeftRib2;
        case CharacterBoneId::RightRib3: return CharacterBoneId::LeftRib3;
        case CharacterBoneId::RightRib4: return CharacterBoneId::LeftRib4;
        case CharacterBoneId::RightRib5: return CharacterBoneId::LeftRib5;
        case CharacterBoneId::RightRib6: return CharacterBoneId::LeftRib6;
        case CharacterBoneId::RightRib7: return CharacterBoneId::LeftRib7;
        case CharacterBoneId::RightRib8: return CharacterBoneId::LeftRib8;
        case CharacterBoneId::RightRib9: return CharacterBoneId::LeftRib9;
        case CharacterBoneId::RightRib10: return CharacterBoneId::LeftRib10;
        case CharacterBoneId::RightRib11: return CharacterBoneId::LeftRib11;
        case CharacterBoneId::RightRib12: return CharacterBoneId::LeftRib12;
        default: return bone;
    }
}

glm::vec3 mirrorPoint(const glm::vec3& p) {
    return glm::vec3(-p.x, p.y, p.z);
}

glm::vec3 toBoneLocal(const std::array<glm::mat4, kCharacterBoneCount>& restWorld,
                      CharacterBoneId bone, const glm::vec3& worldPoint) {
    const glm::mat4 inv = glm::inverse(restWorld[static_cast<size_t>(bone)]);
    return glm::vec3(inv * glm::vec4(worldPoint, 1.0f));
}

float pathSideSign(const std::string& id) {
    const std::string suffix = ".right";
    if (id.size() >= suffix.size() &&
        id.compare(id.size() - suffix.size(), suffix.size(), suffix) == 0)
        return -1.0f;
    return 1.0f;
}

std::string muscleBaseId(const std::string& id) {
    const std::string prefix = "muscle.";
    const size_t prefixLength =
        id.compare(0, prefix.size(), prefix) == 0 ? prefix.size() : 0;
    const size_t dot = id.rfind('.');
    if (dot != std::string::npos && dot >= prefixLength) {
        const std::string suffix = id.substr(dot);
        if (suffix == ".left" || suffix == ".right")
            return id.substr(prefixLength, dot - prefixLength);
    }
    return id.substr(prefixLength);
}

template <typename OffsetFn>
std::vector<glm::vec3> buildAnatomicalPath(const glm::vec3& origin,
                                           const glm::vec3& insertion,
                                           int pointCount,
                                           const OffsetFn& offsetAt) {
    std::vector<glm::vec3> path;
    path.reserve(static_cast<size_t>(pointCount));
    for (int i = 0; i < pointCount; ++i) {
        const float t = static_cast<float>(i) /
                        static_cast<float>(pointCount - 1);
        const glm::vec3 chord = glm::mix(origin, insertion, t);
        path.push_back(chord + offsetAt(t));
    }
    path.front() = origin;
    path.back() = insertion;
    return path;
}

struct MuscleRouteSpec {
    const char* id;
    std::vector<glm::vec3> guides;
};

const std::vector<MuscleRouteSpec>& anatomicalRoutes() {
    static const std::vector<MuscleRouteSpec> routes = {
        {"pectoralis_major", {{0.0650f, 1.4620f, 0.1020f}, {0.1050f, 1.4560f, 0.0850f}, {0.1480f, 1.4460f, 0.0580f}}},
        {"pectoralis_major_clavicular", {{0.0950f, 1.4970f, 0.0680f}, {0.1220f, 1.4860f, 0.0740f}, {0.1520f, 1.4720f, 0.0580f}, {0.1760f, 1.4580f, 0.0400f}}},
        {"pectoralis_major_sternocostal", {{0.0600f, 1.4270f, 0.1030f}, {0.1000f, 1.4280f, 0.0920f}, {0.1450f, 1.4320f, 0.0600f}, {0.1780f, 1.4330f, 0.0360f}}},
        {"pectoralis_major_abdominal", {{0.0750f, 1.3200f, 0.0920f}, {0.1050f, 1.3550f, 0.0820f}, {0.1400f, 1.3900f, 0.0600f}, {0.1760f, 1.4120f, 0.0340f}}},
        {"pectoralis_minor", {{0.1000f, 1.4080f, 0.0680f}, {0.1200f, 1.4350f, 0.0520f}, {0.1330f, 1.4550f, 0.0380f}}},
        {"deltoid_anterior", {{0.1950f, 1.4950f, 0.0420f}, {0.2180f, 1.4600f, 0.0400f}, {0.2320f, 1.4000f, 0.0250f}, {0.2320f, 1.3650f, 0.0100f}}},
        {"deltoid_lateral", {{0.2520f, 1.4900f, 0.0000f}, {0.2620f, 1.4450f, 0.0000f}, {0.2550f, 1.3900f, 0.0000f}, {0.2440f, 1.3600f, 0.0000f}}},
        {"deltoid_posterior", {{0.1880f, 1.4880f, -0.0700f}, {0.2180f, 1.4620f, -0.0580f}, {0.2380f, 1.4150f, -0.0350f}, {0.2320f, 1.3750f, -0.0160f}}},
        {"trapezius", {{0.0450f, 1.6100f, -0.0480f}, {0.0850f, 1.5850f, -0.0640f}, {0.1250f, 1.5450f, -0.0740f}, {0.1520f, 1.5080f, -0.0700f}}},
        {"trapezius_transversus", {{0.0500f, 1.5000f, -0.0820f}, {0.0850f, 1.4920f, -0.0860f}, {0.1200f, 1.4850f, -0.0780f}}},
        {"trapezius_ascendens", {{0.0450f, 1.3750f, -0.0920f}, {0.0750f, 1.4050f, -0.0900f}, {0.1050f, 1.4350f, -0.0800f}}},
        {"latissimus_dorsi", {{0.0850f, 1.2200f, -0.0880f}, {0.1250f, 1.2650f, -0.0820f}, {0.1600f, 1.3150f, -0.0640f}, {0.1880f, 1.3700f, -0.0350f}, {0.2000f, 1.4150f, -0.0080f}}},
        {"rhomboids", {{0.0450f, 1.4230f, -0.0900f}, {0.0750f, 1.4300f, -0.0930f}, {0.1000f, 1.4400f, -0.0920f}}},
        {"rhomboid_major", {{0.0480f, 1.4450f, -0.0850f}, {0.0750f, 1.4380f, -0.0900f}, {0.0980f, 1.4320f, -0.0910f}}},
        {"rhomboid_minor", {{0.0450f, 1.5400f, -0.0680f}, {0.0750f, 1.5120f, -0.0780f}, {0.0950f, 1.4870f, -0.0820f}}},
        {"serratus_anterior", {{0.1180f, 1.3920f, 0.0200f}, {0.1220f, 1.4070f, -0.0050f}, {0.1280f, 1.4250f, -0.0320f}, {0.1320f, 1.4400f, -0.0500f}}},
        {"intercostales_externi", {{0.1500f, 1.3400f, -0.0200f}, {0.1600f, 1.3100f, 0.0300f}, {0.1350f, 1.2900f, 0.0750f}, {0.0850f, 1.2850f, 0.0980f}}},
        {"intercostales_interni", {{0.1420f, 1.3220f, -0.0200f}, {0.1510f, 1.2960f, 0.0250f}, {0.1280f, 1.2790f, 0.0680f}, {0.0840f, 1.2760f, 0.0920f}}},
        {"quadratus_lumborum", {{0.0550f, 1.0200f, -0.0600f}, {0.0480f, 1.1000f, -0.0660f}, {0.0420f, 1.1600f, -0.0640f}}},
        {"sternocleidomastoid", {{0.0520f, 1.5200f, 0.0500f}, {0.0620f, 1.5800f, 0.0300f}, {0.0620f, 1.6400f, 0.0150f}}},
        {"erector_spinae", {{0.0320f, 1.0300f, -0.0720f}, {0.0300f, 1.1300f, -0.0640f}, {0.0320f, 1.2200f, -0.0580f}, {0.0360f, 1.3100f, -0.0660f}, {0.0400f, 1.3800f, -0.0760f}}},
        {"multifidus", {{0.0210f, 1.0100f, -0.0640f}, {0.0180f, 1.0900f, -0.0610f}, {0.0190f, 1.1800f, -0.0580f}, {0.0210f, 1.2700f, -0.0600f}, {0.0220f, 1.3400f, -0.0640f}}},
        {"rectus_abdominis", {{0.0320f, 1.0200f, 0.0880f}, {0.0330f, 1.1000f, 0.0920f}, {0.0340f, 1.1800f, 0.0910f}, {0.0350f, 1.2600f, 0.0920f}, {0.0370f, 1.3200f, 0.0950f}}},
        {"obliques_external", {{0.1220f, 1.3000f, 0.0500f}, {0.1470f, 1.2500f, 0.0480f}, {0.1580f, 1.1800f, 0.0360f}, {0.1530f, 1.1100f, 0.0260f}, {0.1350f, 1.0400f, 0.0220f}}},
        {"obliques_internal", {{0.0950f, 1.0200f, 0.0320f}, {0.1150f, 1.0800f, 0.0400f}, {0.1250f, 1.1500f, 0.0450f}, {0.1150f, 1.2300f, 0.0520f}, {0.0950f, 1.2900f, 0.0560f}}},
        {"transversus_abdominis", {{0.1150f, 1.0100f, 0.0000f}, {0.1380f, 1.0700f, 0.0100f}, {0.1500f, 1.1500f, 0.0150f}, {0.1400f, 1.2200f, 0.0300f}, {0.1100f, 1.2600f, 0.0550f}}},
        {"gluteus_maximus", {{0.1050f, 0.9450f, -0.0950f}, {0.1450f, 0.9300f, -0.0880f}, {0.1550f, 0.9000f, -0.0650f}, {0.1380f, 0.8750f, -0.0450f}}},
        {"gluteus_medius", {{0.1420f, 1.0050f, -0.0400f}, {0.1550f, 0.9850f, -0.0340f}, {0.1500f, 0.9550f, -0.0240f}, {0.1340f, 0.9350f, -0.0160f}}},
        {"gluteus_minimus", {{0.1150f, 0.9950f, -0.0240f}, {0.1320f, 0.9800f, -0.0200f}, {0.1280f, 0.9550f, -0.0100f}}},
        {"tensor_fasciae_latae", {{0.1280f, 0.9600f, 0.0350f}, {0.1400f, 0.9000f, 0.0180f}, {0.1420f, 0.8000f, 0.0000f}, {0.1350f, 0.6900f, 0.0040f}, {0.1220f, 0.6000f, 0.0100f}}},
        {"iliopsoas", {{0.0420f, 1.1700f, 0.0220f}, {0.0600f, 1.1000f, 0.0360f}, {0.0760f, 1.0200f, 0.0340f}, {0.0880f, 0.9600f, 0.0240f}, {0.0960f, 0.9250f, 0.0140f}}},
        {"pectineus", {{0.0450f, 0.9150f, 0.0300f}, {0.0580f, 0.8950f, 0.0240f}, {0.0680f, 0.8800f, 0.0140f}}},
        {"piriformis", {{0.0750f, 0.9500f, -0.0800f}, {0.1050f, 0.9450f, -0.0600f}, {0.1200f, 0.9350f, -0.0350f}}},
        {"obturator_internus", {{0.0650f, 0.9000f, -0.0400f}, {0.0900f, 0.9150f, -0.0450f}, {0.1150f, 0.9250f, -0.0300f}}},
        {"obturator_externus", {{0.0450f, 0.9000f, -0.0100f}, {0.0650f, 0.9000f, -0.0250f}, {0.0850f, 0.9050f, -0.0200f}}},
        {"quadratus_femoris", {{0.0720f, 0.9000f, -0.0600f}, {0.0960f, 0.9050f, -0.0480f}}},
        {"puborectalis", {{0.0140f, 0.9060f, 0.0320f}, {0.0110f, 0.8820f, -0.0100f}, {0.0060f, 0.8580f, -0.0420f}}},
        {"pubococcygeus", {{0.0170f, 0.9020f, 0.0300f}, {0.0140f, 0.8720f, -0.0160f}, {0.0080f, 0.8420f, -0.0520f}}},
        {"iliococcygeus", {{0.0430f, 0.8990f, 0.0200f}, {0.0320f, 0.8720f, -0.0140f}, {0.0180f, 0.8450f, -0.0440f}}},
        {"coccygeus", {{0.0320f, 0.8720f, -0.0100f}, {0.0240f, 0.8620f, -0.0280f}, {0.0140f, 0.8550f, -0.0420f}}},
        {"biceps_brachii", {{0.2160f, 1.2750f, 0.0320f}, {0.2200f, 1.2450f, 0.0320f}, {0.2220f, 1.2150f, 0.0260f}}},
        {"biceps_long_head", {{0.1860f, 1.4700f, 0.0220f}, {0.1990f, 1.4300f, 0.0360f}, {0.2070f, 1.3800f, 0.0400f}, {0.2120f, 1.3200f, 0.0380f}, {0.2160f, 1.2600f, 0.0320f}}},
        {"biceps_short_head", {{0.1840f, 1.4620f, 0.0380f}, {0.1980f, 1.4200f, 0.0440f}, {0.2080f, 1.3700f, 0.0420f}, {0.2140f, 1.3100f, 0.0380f}, {0.2180f, 1.2500f, 0.0300f}}},
        {"brachialis", {{0.2140f, 1.2950f, 0.0180f}, {0.2150f, 1.2600f, 0.0220f}, {0.2100f, 1.2250f, 0.0180f}}},
        {"coracobrachialis", {{0.1800f, 1.4600f, 0.0320f}, {0.1950f, 1.4250f, 0.0300f}, {0.2040f, 1.3850f, 0.0240f}, {0.2100f, 1.3450f, 0.0140f}}},
        {"triceps_long_head", {{0.1720f, 1.4350f, -0.0600f}, {0.1880f, 1.3900f, -0.0600f}, {0.1980f, 1.3400f, -0.0520f}, {0.2030f, 1.2800f, -0.0420f}, {0.2030f, 1.2300f, -0.0320f}}},
        {"triceps_lateral_head", {{0.2400f, 1.3450f, -0.0320f}, {0.2380f, 1.3100f, -0.0400f}, {0.2300f, 1.2700f, -0.0400f}, {0.2200f, 1.2300f, -0.0340f}}},
        {"triceps_medial_head", {{0.2040f, 1.2820f, -0.0320f}, {0.2060f, 1.2550f, -0.0360f}, {0.2040f, 1.2250f, -0.0340f}}},
        {"anconeus", {{0.2180f, 1.2070f, -0.0300f}, {0.2120f, 1.1990f, -0.0320f}}},
        {"teres_major", {{0.1420f, 1.4150f, -0.0760f}, {0.1650f, 1.4250f, -0.0600f}, {0.1880f, 1.4320f, -0.0320f}}},
        {"teres_minor", {{0.1600f, 1.4550f, -0.0740f}, {0.1820f, 1.4570f, -0.0480f}, {0.1950f, 1.4580f, -0.0260f}}},
        {"infraspinatus", {{0.1440f, 1.4450f, -0.0800f}, {0.1680f, 1.4520f, -0.0600f}, {0.1880f, 1.4580f, -0.0320f}}},
        {"supraspinatus", {{0.1250f, 1.4820f, -0.0540f}, {0.1520f, 1.4820f, -0.0380f}, {0.1740f, 1.4760f, -0.0180f}}},
        {"subscapularis", {{0.1400f, 1.4480f, -0.0400f}, {0.1620f, 1.4550f, -0.0220f}, {0.1820f, 1.4600f, -0.0040f}}},
        {"forearm_flexor_carpi_radialis", {{0.1900f, 1.1700f, 0.0280f}, {0.1980f, 1.1300f, 0.0320f}, {0.2100f, 1.0800f, 0.0280f}, {0.2200f, 1.0200f, 0.0200f}, {0.2260f, 0.9700f, 0.0140f}}},
        {"forearm_flexor_carpi_ulnaris", {{0.1860f, 1.1700f, 0.0040f}, {0.1880f, 1.1300f, 0.0080f}, {0.1900f, 1.0800f, 0.0020f}, {0.1920f, 1.0200f, -0.0040f}}},
        {"forearm_flexor_digitorum_superficialis", {{0.1920f, 1.1600f, 0.0180f}, {0.2000f, 1.1200f, 0.0220f}, {0.2080f, 1.0700f, 0.0200f}, {0.2130f, 1.0200f, 0.0160f}, {0.2100f, 0.9750f, 0.0100f}}},
        {"forearm_flexor_digitorum_profundus", {{0.1980f, 1.1500f, 0.0160f}, {0.2020f, 1.1100f, 0.0220f}, {0.2080f, 1.0600f, 0.0200f}, {0.2120f, 1.0100f, 0.0140f}}},
        {"forearm_flexor_pollicis_longus", {{0.2160f, 1.1500f, 0.0220f}, {0.2200f, 1.1000f, 0.0260f}, {0.2260f, 1.0400f, 0.0220f}, {0.2340f, 0.9800f, 0.0180f}}},
        {"pronator_teres", {{0.1980f, 1.1750f, 0.0280f}, {0.2100f, 1.1500f, 0.0320f}, {0.2200f, 1.1200f, 0.0260f}}},
        {"palmaris_longus", {{0.1940f, 1.1600f, 0.0280f}, {0.2000f, 1.1000f, 0.0280f}, {0.2040f, 1.0300f, 0.0220f}, {0.2050f, 0.9800f, 0.0160f}}},
        {"brachioradialis", {{0.2380f, 1.2600f, 0.0280f}, {0.2420f, 1.2000f, 0.0360f}, {0.2400f, 1.1300f, 0.0340f}, {0.2350f, 1.0600f, 0.0240f}}},
        {"forearm_extensor_carpi_radialis", {{0.2360f, 1.1600f, -0.0200f}, {0.2380f, 1.1200f, -0.0260f}, {0.2320f, 1.0600f, -0.0220f}, {0.2220f, 1.0000f, -0.0160f}}},
        {"forearm_extensor_carpi_radialis_longus", {{0.2380f, 1.2350f, -0.0200f}, {0.2440f, 1.1900f, -0.0260f}, {0.2440f, 1.1300f, -0.0260f}, {0.2400f, 1.0600f, -0.0200f}, {0.2340f, 1.0000f, -0.0120f}}},
        {"forearm_extensor_carpi_radialis_brevis", {{0.2380f, 1.2000f, -0.0260f}, {0.2400f, 1.1500f, -0.0320f}, {0.2360f, 1.0900f, -0.0300f}, {0.2280f, 1.0200f, -0.0220f}}},
        {"forearm_extensor_digitorum", {{0.2360f, 1.1600f, -0.0320f}, {0.2370f, 1.1100f, -0.0360f}, {0.2310f, 1.0500f, -0.0320f}, {0.2220f, 1.0000f, -0.0280f}}},
        {"forearm_extensor_carpi_ulnaris", {{0.2040f, 1.1600f, -0.0340f}, {0.1940f, 1.1100f, -0.0340f}, {0.1850f, 1.0500f, -0.0260f}, {0.1800f, 0.9900f, -0.0120f}}},
        {"forearm_extensor_digiti_minimi", {{0.2220f, 1.1900f, -0.0340f}, {0.2140f, 1.1400f, -0.0400f}, {0.2040f, 1.0800f, -0.0360f}, {0.1920f, 1.0100f, -0.0240f}}},
        {"supinator", {{0.2140f, 1.1850f, 0.0120f}, {0.2220f, 1.1650f, 0.0180f}, {0.2260f, 1.1500f, 0.0140f}}},
        {"pronator_quadratus", {{0.2030f, 1.0320f, 0.0090f}, {0.2120f, 1.0310f, 0.0110f}}},
        {"forearm_extensor_pollicis_longus", {{0.2060f, 1.1000f, -0.0340f}, {0.2100f, 1.0400f, -0.0380f}, {0.2240f, 0.9900f, -0.0240f}, {0.2450f, 0.9400f, -0.0040f}, {0.2520f, 0.9000f, 0.0100f}}},
        {"forearm_extensor_pollicis_brevis", {{0.2300f, 1.1200f, -0.0320f}, {0.2380f, 1.0600f, -0.0340f}, {0.2520f, 1.0100f, -0.0200f}, {0.2620f, 0.9600f, -0.0020f}}},
        {"rectus_femoris", {{0.0840f, 0.9300f, 0.0560f}, {0.0900f, 0.8700f, 0.0680f}, {0.0920f, 0.8000f, 0.0700f}, {0.0920f, 0.7100f, 0.0640f}, {0.0900f, 0.6200f, 0.0560f}, {0.0900f, 0.5500f, 0.0520f}}},
        {"vastus_lateralis", {{0.1480f, 0.8000f, 0.0140f}, {0.1560f, 0.7400f, 0.0260f}, {0.1520f, 0.6700f, 0.0300f}, {0.1380f, 0.6000f, 0.0320f}, {0.1180f, 0.5500f, 0.0380f}}},
        {"vastus_medialis", {{0.0440f, 0.7400f, 0.0260f}, {0.0400f, 0.6900f, 0.0400f}, {0.0460f, 0.6300f, 0.0500f}, {0.0600f, 0.5800f, 0.0520f}, {0.0740f, 0.5400f, 0.0500f}}},
        {"vastus_intermedius", {{0.0900f, 0.7400f, 0.0380f}, {0.0910f, 0.6800f, 0.0420f}, {0.0910f, 0.6100f, 0.0420f}}},
        {"biceps_femoris", {{0.0750f, 0.8800f, -0.0720f}, {0.1020f, 0.8200f, -0.0820f}, {0.1180f, 0.7400f, -0.0780f}, {0.1250f, 0.6500f, -0.0640f}, {0.1220f, 0.5600f, -0.0400f}}},
        {"semitendinosus", {{0.0600f, 0.8700f, -0.0760f}, {0.0700f, 0.8000f, -0.0880f}, {0.0740f, 0.7200f, -0.0880f}, {0.0720f, 0.6300f, -0.0760f}, {0.0700f, 0.5500f, -0.0420f}}},
        {"semimembranosus", {{0.0720f, 0.8600f, -0.0800f}, {0.0820f, 0.8000f, -0.0900f}, {0.0860f, 0.7200f, -0.0880f}, {0.0840f, 0.6400f, -0.0740f}, {0.0800f, 0.5600f, -0.0460f}}},
        {"adductor_longus", {{0.0420f, 0.9000f, 0.0300f}, {0.0580f, 0.8650f, 0.0300f}, {0.0680f, 0.8200f, 0.0220f}}},
        {"adductor_brevis", {{0.0450f, 0.8970f, -0.0040f}, {0.0600f, 0.8600f, 0.0000f}, {0.0700f, 0.8200f, 0.0020f}}},
        {"adductor_magnus", {{0.0550f, 0.8700f, -0.0380f}, {0.0620f, 0.8000f, -0.0420f}, {0.0680f, 0.7200f, -0.0420f}, {0.0740f, 0.6400f, -0.0320f}}},
        {"sartorius", {{0.1150f, 0.9300f, 0.0480f}, {0.1180f, 0.8700f, 0.0520f}, {0.1080f, 0.8000f, 0.0500f}, {0.0920f, 0.7200f, 0.0440f}, {0.0730f, 0.6300f, 0.0320f}, {0.0650f, 0.5500f, 0.0200f}}},
        {"gracilis", {{0.0320f, 0.8800f, 0.0240f}, {0.0330f, 0.8000f, 0.0320f}, {0.0390f, 0.7000f, 0.0340f}, {0.0480f, 0.6000f, 0.0300f}, {0.0580f, 0.5300f, 0.0200f}}},
        {"tibialis_anterior", {{0.1040f, 0.4300f, 0.0320f}, {0.1030f, 0.3800f, 0.0340f}, {0.0980f, 0.3100f, 0.0300f}, {0.0860f, 0.2300f, 0.0240f}, {0.0740f, 0.1500f, 0.0200f}}},
        {"tibialis_posterior", {{0.0920f, 0.4200f, -0.0380f}, {0.0860f, 0.3700f, -0.0420f}, {0.0780f, 0.3000f, -0.0380f}, {0.0700f, 0.2000f, -0.0280f}, {0.0740f, 0.1200f, -0.0160f}}},
        {"gastrocnemius_medialis", {{0.0550f, 0.4900f, -0.0460f}, {0.0520f, 0.4400f, -0.0620f}, {0.0600f, 0.3800f, -0.0720f}, {0.0720f, 0.3100f, -0.0700f}, {0.0820f, 0.2300f, -0.0620f}}},
        {"gastrocnemius_lateralis", {{0.1300f, 0.4900f, -0.0460f}, {0.1340f, 0.4400f, -0.0620f}, {0.1260f, 0.3800f, -0.0700f}, {0.1100f, 0.3100f, -0.0680f}, {0.0960f, 0.2300f, -0.0600f}}},
        {"soleus", {{0.0950f, 0.3300f, -0.0480f}, {0.0940f, 0.2900f, -0.0580f}, {0.0920f, 0.2300f, -0.0600f}, {0.0900f, 0.1600f, -0.0580f}}},
        {"peroneus_longus", {{0.1320f, 0.4400f, 0.0120f}, {0.1360f, 0.3900f, 0.0160f}, {0.1320f, 0.3200f, 0.0080f}, {0.1260f, 0.2400f, -0.0020f}, {0.1260f, 0.1600f, -0.0100f}, {0.1080f, 0.0900f, -0.0040f}}},
        {"peroneus_brevis", {{0.1320f, 0.3500f, -0.0060f}, {0.1360f, 0.2900f, -0.0080f}, {0.1330f, 0.2200f, -0.0120f}, {0.1290f, 0.1500f, -0.0120f}, {0.1270f, 0.0900f, -0.0060f}}},
        {"extensor_digitorum_longus", {{0.1060f, 0.4300f, 0.0320f}, {0.1080f, 0.3700f, 0.0360f}, {0.1080f, 0.2900f, 0.0300f}, {0.1060f, 0.2000f, 0.0240f}, {0.1000f, 0.1100f, 0.0220f}}},
        {"extensor_hallucis_longus", {{0.1080f, 0.4000f, 0.0240f}, {0.1020f, 0.3400f, 0.0280f}, {0.0980f, 0.2600f, 0.0260f}, {0.0940f, 0.1700f, 0.0260f}, {0.0900f, 0.0900f, 0.0440f}, {0.0860f, 0.0400f, 0.0750f}}},
        {"flexor_digitorum_longus", {{0.0860f, 0.4000f, -0.0320f}, {0.0780f, 0.3300f, -0.0340f}, {0.0700f, 0.2400f, -0.0280f}, {0.0700f, 0.1500f, -0.0180f}, {0.0800f, 0.0900f, 0.0040f}, {0.0880f, 0.0600f, 0.0600f}}},
        {"flexor_hallucis_longus", {{0.1020f, 0.3800f, -0.0380f}, {0.0900f, 0.3100f, -0.0420f}, {0.0780f, 0.2300f, -0.0360f}, {0.0740f, 0.1500f, -0.0220f}, {0.0800f, 0.0800f, 0.0100f}, {0.0840f, 0.0400f, 0.0600f}}},
        {"diaphragm", {{0.0000f, 1.2800f, 0.0450f}, {0.0000f, 1.3500f, 0.0820f}, {0.0000f, 1.3900f, 0.0950f}}},
        {"frontalis", {{0.0360f, 1.8050f, 0.0820f}, {0.0410f, 1.7890f, 0.0890f}, {0.0440f, 1.7750f, 0.0920f}}},
        {"temporalis", {{0.0740f, 1.7860f, 0.0180f}, {0.0690f, 1.7680f, 0.0300f}, {0.0640f, 1.7530f, 0.0380f}}},
        {"orbicularis_oculi", {{0.0350f, 1.7600f, 0.0980f}, {0.0550f, 1.7400f, 0.0940f}, {0.0380f, 1.7170f, 0.0960f}, {0.0230f, 1.7190f, 0.0980f}}},
        {"zygomaticus_major", {{0.0480f, 1.7260f, 0.0720f}, {0.0400f, 1.6970f, 0.0860f}, {0.0320f, 1.6780f, 0.0940f}}},
        {"zygomaticus_minor", {{0.0390f, 1.7300f, 0.0840f}, {0.0320f, 1.7040f, 0.0950f}}},
        {"risorius", {{0.0500f, 1.7000f, 0.0660f}, {0.0400f, 1.6820f, 0.0860f}}},
        {"buccinator", {{0.0400f, 1.6880f, 0.0660f}, {0.0340f, 1.6750f, 0.0840f}}},
        {"masseter", {{0.0600f, 1.7280f, 0.0350f}, {0.0530f, 1.7000f, 0.0270f}}},
        {"orbicularis_oris", {{0.0170f, 1.6850f, 0.1040f}, {0.0064f, 1.6860f, 0.1053f}}},
        {"mentalis", {{0.0120f, 1.6650f, 0.0930f}, {0.0120f, 1.6710f, 0.0960f}}},
        {"depressor_anguli_oris", {{0.0350f, 1.6560f, 0.0900f}, {0.0320f, 1.6620f, 0.0950f}}},
        {"nasalis", {{0.0120f, 1.7200f, 0.1010f}, {0.0140f, 1.7280f, 0.1040f}}},
        {"platysma", {{0.0550f, 1.5800f, 0.0700f}, {0.0500f, 1.6200f, 0.0730f}, {0.0420f, 1.6600f, 0.0750f}}},
        {"corrugator_supercilii", {{0.0106f, 1.7562f, 0.0679f}, {0.0180f, 1.7551f, 0.0700f}, {0.0244f, 1.7541f, 0.0722f}, {0.0276f, 1.7530f, 0.0732f}}},
        {"procerus", {{0.0000f, 1.7360f, 0.0679f}, {0.0000f, 1.7456f, 0.0700f}, {0.0000f, 1.7530f, 0.0711f}, {0.0000f, 1.7594f, 0.0722f}}},
        {"levator_labii_superioris", {{0.0255f, 1.7212f, 0.0679f}, {0.0233f, 1.7084f, 0.0732f}, {0.0191f, 1.6893f, 0.0796f}, {0.0138f, 1.6745f, 0.0806f}}},
        {"levator_labii_superioris_alaeque_nasi", {{0.0149f, 1.7382f, 0.0679f}, {0.0138f, 1.7212f, 0.0732f}, {0.0127f, 1.7000f, 0.0796f}, {0.0117f, 1.6851f, 0.0817f}}},
        {"levator_anguli_oris", {{0.0265f, 1.7021f, 0.0679f}, {0.0265f, 1.6893f, 0.0722f}, {0.0255f, 1.6766f, 0.0753f}, {0.0244f, 1.6649f, 0.0775f}}},
        {"depressor_labii_inferioris", {{0.0212f, 1.6458f, 0.0552f}, {0.0202f, 1.6480f, 0.0647f}, {0.0170f, 1.6511f, 0.0732f}, {0.0149f, 1.6554f, 0.0806f}}},
        {"occipitalis", {{0.0280f, 1.7600f, -0.0850f}, {0.0300f, 1.7900f, -0.0650f}}},
        {"pterygoideus_medialis", {{0.0360f, 1.6820f, -0.0260f}, {0.0420f, 1.6700f, -0.0100f}}},
        {"pterygoideus_lateralis", {{0.0500f, 1.7100f, -0.0040f}, {0.0500f, 1.6960f, 0.0140f}}},
        {"scalenus_anterior", {{0.0380f, 1.5300f, 0.0050f}, {0.0500f, 1.4950f, 0.0180f}}},
        {"scalenus_medius", {{0.0420f, 1.5350f, -0.0160f}, {0.0620f, 1.5000f, -0.0080f}}},
        {"scalenus_posterior", {{0.0450f, 1.5050f, -0.0350f}, {0.0660f, 1.4750f, -0.0260f}}},
        {"longus_capitis", {{0.0200f, 1.5800f, -0.0120f}, {0.0200f, 1.6200f, -0.0170f}}},
        {"longus_colli", {{0.0200f, 1.4400f, -0.0200f}, {0.0200f, 1.4000f, -0.0300f}}},
        {"splenius_capitis", {{0.0350f, 1.5900f, -0.0650f}, {0.0500f, 1.6300f, -0.0700f}}},
        {"splenius_cervicis", {{0.0300f, 1.5300f, -0.0680f}, {0.0320f, 1.5550f, -0.0620f}}},
        {"levator_scapulae", {{0.0550f, 1.5350f, -0.0550f}, {0.0900f, 1.5000f, -0.0680f}}},
        {"digastricus", {{0.0150f, 1.6300f, 0.0200f}, {0.0160f, 1.6050f, 0.0340f}}},
        {"mylohyoideus", {{0.0260f, 1.6040f, 0.0460f}, {0.0190f, 1.5930f, 0.0450f}}},
        {"geniohyoideus", {{0.0100f, 1.5980f, 0.0600f}}},
        {"stylohyoideus", {{0.0300f, 1.6100f, 0.0150f}}},
        {"sternohyoideus", {{0.0200f, 1.5300f, 0.0600f}, {0.0180f, 1.5600f, 0.0520f}}},
        {"omohyoideus", {{0.0650f, 1.5300f, 0.0100f}, {0.0300f, 1.5600f, 0.0350f}}},
        {"sternothyroideus", {{0.0180f, 1.5100f, 0.0650f}, {0.0180f, 1.5450f, 0.0570f}}},
        {"thyrohyoideus", {{0.0180f, 1.5740f, 0.0480f}}},
        {"subclavius", {{0.0650f, 1.4900f, 0.0420f}}},
        {"transversus_thoracis", {{0.0450f, 1.3700f, 0.0750f}, {0.0700f, 1.3800f, 0.0480f}}},
        {"iliocostalis", {{0.0750f, 1.0600f, -0.0500f}, {0.0900f, 1.1800f, -0.0380f}, {0.1000f, 1.2500f, -0.0260f}}},
        {"longissimus", {{0.0450f, 1.1000f, -0.0600f}, {0.0450f, 1.2600f, -0.0640f}, {0.0480f, 1.3700f, -0.0740f}}},
        {"spinalis", {{0.0280f, 1.1200f, -0.0600f}, {0.0280f, 1.2800f, -0.0680f}}},
        {"rotatores", {{0.0150f, 1.4100f, -0.0700f}}},
        {"serratus_posterior_superior", {{0.0500f, 1.4700f, -0.0600f}, {0.0750f, 1.4400f, -0.0400f}}},
        {"serratus_posterior_inferior", {{0.0550f, 1.2900f, -0.0520f}, {0.0820f, 1.2650f, -0.0180f}}},
        {"extensor_indicis", {{0.2050f, 1.0600f, -0.0180f}, {0.2120f, 0.9800f, -0.0100f}}},
        {"abductor_pollicis_longus", {{0.2150f, 1.0800f, -0.0160f}, {0.2280f, 1.0100f, 0.0000f}}},
        {"abductor_pollicis_brevis", {{0.2300f, 0.9300f, 0.0220f}}},
        {"flexor_pollicis_brevis", {{0.2360f, 0.9200f, 0.0180f}}},
        {"opponens_pollicis", {{0.2220f, 0.9250f, 0.0060f}}},
        {"adductor_pollicis", {{0.2300f, 0.9220f, 0.0160f}}},
        {"abductor_digiti_minimi", {{0.1800f, 0.9250f, 0.0100f}}},
        {"flexor_digiti_minimi_brevis", {{0.1820f, 0.9200f, 0.0140f}}},
        {"opponens_digiti_minimi", {{0.1860f, 0.9280f, 0.0060f}}},
        {"lumbrical_1", {{0.2290f, 0.9100f, 0.0080f}}},
        {"lumbrical_2", {{0.2120f, 0.9100f, 0.0080f}}},
        {"lumbrical_3", {{0.1980f, 0.9100f, 0.0080f}}},
        {"lumbrical_4", {{0.1820f, 0.9120f, 0.0080f}}},
        {"dorsal_interossei_1", {{0.2300f, 0.9130f, 0.0040f}}},
        {"dorsal_interossei_2", {{0.2130f, 0.9120f, 0.0040f}}},
        {"dorsal_interossei_3", {{0.1990f, 0.9120f, 0.0040f}}},
        {"dorsal_interossei_4", {{0.1840f, 0.9150f, 0.0040f}}},
        {"palmar_interossei_1", {{0.2290f, 0.9120f, 0.0060f}}},
        {"palmar_interossei_2", {{0.2040f, 0.9130f, 0.0060f}, {0.1980f, 0.9080f, 0.0060f}}},
        {"palmar_interossei_3", {{0.1820f, 0.9140f, 0.0060f}}},
        {"pyramidalis", {{0.0140f, 1.0000f, 0.0860f}}},
        {"psoas_major", {{0.0450f, 1.1200f, 0.0200f}, {0.0620f, 1.0400f, 0.0260f}, {0.0760f, 0.9600f, 0.0180f}}},
        {"iliacus", {{0.0620f, 0.9550f, 0.0260f}, {0.0740f, 0.9250f, 0.0180f}}},
        {"gemellus_superior", {{0.0850f, 0.9230f, -0.0420f}, {0.1080f, 0.9260f, -0.0280f}}},
        {"gemellus_inferior", {{0.0880f, 0.9100f, -0.0440f}, {0.1100f, 0.9180f, -0.0280f}}},
        {"biceps_femoris_long_head", {{0.0780f, 0.8600f, -0.0740f}, {0.1050f, 0.7600f, -0.0780f}, {0.1180f, 0.6300f, -0.0540f}}},
        {"biceps_femoris_short_head", {{0.1080f, 0.7000f, -0.0620f}, {0.1150f, 0.5800f, -0.0400f}}},
        {"popliteus", {{0.1050f, 0.4850f, -0.0360f}, {0.1000f, 0.4550f, -0.0320f}}},
        {"articularis_genus", {{0.0890f, 0.6400f, 0.0400f}, {0.0900f, 0.5800f, 0.0480f}}},
        {"plantaris", {{0.0950f, 0.4300f, -0.0500f}, {0.0920f, 0.3000f, -0.0600f}, {0.0900f, 0.1500f, -0.0600f}}},
        {"extensor_digitorum_brevis", {{0.1000f, 0.0500f, 0.0150f}, {0.1000f, 0.0400f, 0.0500f}}},
        {"extensor_hallucis_brevis", {{0.0840f, 0.0500f, 0.0180f}, {0.0860f, 0.0400f, 0.0520f}}},
        {"abductor_hallucis", {{0.0760f, 0.0260f, 0.0060f}, {0.0780f, 0.0280f, 0.0450f}}},
        {"flexor_digitorum_brevis", {{0.0920f, 0.0240f, 0.0080f}, {0.0960f, 0.0260f, 0.0480f}}},
        {"abductor_digiti_minimi_pedis", {{0.1120f, 0.0260f, 0.0080f}, {0.1160f, 0.0280f, 0.0420f}}},
        {"quadratus_plantae", {{0.0960f, 0.0240f, 0.0060f}, {0.1020f, 0.0250f, 0.0400f}}},
        {"lumbricals_pedis", {{0.0960f, 0.0290f, 0.0580f}}},
        {"flexor_hallucis_brevis", {{0.0840f, 0.0260f, 0.0080f}, {0.0840f, 0.0280f, 0.0420f}}},
        {"adductor_hallucis", {{0.0940f, 0.0260f, 0.0100f}, {0.0900f, 0.0280f, 0.0440f}}},
        {"flexor_digiti_minimi_brevis_pedis", {{0.1140f, 0.0300f, 0.0500f}}},
        {"plantar_interossei", {{0.0920f, 0.0260f, 0.0620f}}},
        {"dorsal_interossei_pedis", {{0.1010f, 0.0300f, 0.0620f}}},
    };
    return routes;
}

const MuscleRouteSpec* findAnatomicalRoute(const std::string& base) {
    for (const MuscleRouteSpec& route : anatomicalRoutes()) {
        if (base == route.id) return &route;
    }
    return nullptr;
}

struct MuscleMorphologySpec {
    const char* id;
    MuscleArchitecture architecture;
    float peak;
    float width;
    float proximalRadius;
    float distalRadius;
    float segmentation;
    float proximalTendon;
    float distalTendon;
    float aponeurosis;
    glm::vec3 originExtent;
    glm::vec3 insertionExtent;
    float pennationDeg;
};

const std::vector<MuscleMorphologySpec>& morphologySpecs() {
    static const std::vector<MuscleMorphologySpec> specs = {
        {"pectoralis_major", MuscleArchitecture::Convergent, 0.580f, 1.350f, 0.340f, 0.460f, 0.000f, 0.100f, 0.080f, 0.550f, {0.0400f, 0.0400f, 0.0060f}, {0.0240f, 0.0150f, 0.0080f}, 0.0f},
        {"pectoralis_major_clavicular", MuscleArchitecture::Convergent, 0.520f, 1.250f, 0.380f, 0.420f, 0.000f, 0.080f, 0.080f, 0.350f, {0.0360f, 0.0080f, 0.0080f}, {0.0200f, 0.0120f, 0.0080f}, 0.0f},
        {"pectoralis_major_sternocostal", MuscleArchitecture::Convergent, 0.600f, 1.450f, 0.340f, 0.440f, 0.000f, 0.080f, 0.080f, 0.450f, {0.0450f, 0.0350f, 0.0100f}, {0.0240f, 0.0150f, 0.0080f}, 0.0f},
        {"pectoralis_major_abdominal", MuscleArchitecture::Convergent, 0.660f, 1.300f, 0.420f, 0.360f, 0.000f, 0.100f, 0.080f, 0.300f, {0.0360f, 0.0250f, 0.0080f}, {0.0180f, 0.0100f, 0.0070f}, 0.0f},
        {"pectoralis_minor", MuscleArchitecture::Convergent, 0.550f, 1.100f, 0.420f, 0.380f, 0.000f, 0.120f, 0.140f, 0.250f, {0.0280f, 0.0220f, 0.0060f}, {0.0100f, 0.0060f, 0.0060f}, 0.0f},
        {"deltoid_anterior", MuscleArchitecture::Fusiform, 0.500f, 1.200f, 0.320f, 0.360f, 0.000f, 0.080f, 0.100f, 0.000f, {0.0400f, 0.0080f, 0.0080f}, {0.0120f, 0.0100f, 0.0080f}, 0.0f},
        {"deltoid_lateral", MuscleArchitecture::Multipennate, 0.480f, 1.150f, 0.340f, 0.340f, 0.000f, 0.060f, 0.100f, 0.350f, {0.0120f, 0.0080f, 0.0100f}, {0.0120f, 0.0100f, 0.0080f}, 18.0f},
        {"deltoid_posterior", MuscleArchitecture::Unipennate, 0.460f, 1.200f, 0.360f, 0.340f, 0.000f, 0.080f, 0.100f, 0.100f, {0.0300f, 0.0080f, 0.0080f}, {0.0120f, 0.0100f, 0.0080f}, 10.0f},
        {"trapezius", MuscleArchitecture::Convergent, 0.520f, 1.400f, 0.320f, 0.380f, 0.000f, 0.080f, 0.080f, 0.450f, {0.0300f, 0.0400f, 0.0080f}, {0.0500f, 0.0180f, 0.0080f}, 0.0f},
        {"trapezius_transversus", MuscleArchitecture::Convergent, 0.500f, 1.350f, 0.360f, 0.400f, 0.000f, 0.080f, 0.080f, 0.400f, {0.0300f, 0.0300f, 0.0080f}, {0.0450f, 0.0180f, 0.0080f}, 0.0f},
        {"trapezius_ascendens", MuscleArchitecture::Convergent, 0.540f, 1.300f, 0.400f, 0.340f, 0.000f, 0.100f, 0.080f, 0.350f, {0.0300f, 0.0450f, 0.0080f}, {0.0400f, 0.0200f, 0.0080f}, 0.0f},
        {"latissimus_dorsi", MuscleArchitecture::Convergent, 0.460f, 1.500f, 0.300f, 0.280f, 0.000f, 0.120f, 0.060f, 0.550f, {0.0600f, 0.0750f, 0.0100f}, {0.0240f, 0.0160f, 0.0080f}, 0.0f},
        {"rhomboids", MuscleArchitecture::ParallelStrap, 0.500f, 1.100f, 0.440f, 0.420f, 0.000f, 0.100f, 0.120f, 0.150f, {0.0250f, 0.0300f, 0.0060f}, {0.0300f, 0.0150f, 0.0060f}, 0.0f},
        {"rhomboid_major", MuscleArchitecture::ParallelStrap, 0.500f, 1.100f, 0.400f, 0.420f, 0.000f, 0.100f, 0.120f, 0.100f, {0.0300f, 0.0300f, 0.0060f}, {0.0300f, 0.0120f, 0.0060f}, 0.0f},
        {"rhomboid_minor", MuscleArchitecture::ParallelStrap, 0.480f, 1.050f, 0.400f, 0.440f, 0.000f, 0.100f, 0.120f, 0.100f, {0.0200f, 0.0180f, 0.0050f}, {0.0250f, 0.0100f, 0.0050f}, 0.0f},
        {"serratus_anterior", MuscleArchitecture::Convergent, 0.450f, 1.150f, 0.420f, 0.300f, 0.000f, 0.100f, 0.120f, 0.200f, {0.0400f, 0.0550f, 0.0080f}, {0.0300f, 0.0350f, 0.0080f}, 0.0f},
        {"intercostales_externi", MuscleArchitecture::ParallelStrap, 0.500f, 1.350f, 0.360f, 0.360f, 0.000f, 0.100f, 0.100f, 0.250f, {0.0450f, 0.0300f, 0.0080f}, {0.0400f, 0.0250f, 0.0080f}, 0.0f},
        {"intercostales_interni", MuscleArchitecture::ParallelStrap, 0.500f, 1.300f, 0.380f, 0.380f, 0.000f, 0.100f, 0.100f, 0.200f, {0.0400f, 0.0250f, 0.0070f}, {0.0350f, 0.0220f, 0.0070f}, 0.0f},
        {"quadratus_lumborum", MuscleArchitecture::ParallelStrap, 0.500f, 1.200f, 0.400f, 0.360f, 0.000f, 0.100f, 0.100f, 0.150f, {0.0200f, 0.0250f, 0.0070f}, {0.0180f, 0.0150f, 0.0060f}, 0.0f},
        {"sternocleidomastoid", MuscleArchitecture::ParallelStrap, 0.460f, 1.180f, 0.380f, 0.320f, 0.000f, 0.100f, 0.100f, 0.150f, {0.0120f, 0.0100f, 0.0060f}, {0.0140f, 0.0100f, 0.0050f}, 0.0f},
        {"erector_spinae", MuscleArchitecture::ParallelStrap, 0.500f, 1.250f, 0.520f, 0.460f, 0.000f, 0.100f, 0.120f, 0.150f, {0.0350f, 0.0600f, 0.0080f}, {0.0300f, 0.0400f, 0.0080f}, 0.0f},
        {"multifidus", MuscleArchitecture::ParallelStrap, 0.500f, 1.100f, 0.460f, 0.440f, 0.000f, 0.120f, 0.120f, 0.100f, {0.0200f, 0.0400f, 0.0060f}, {0.0200f, 0.0300f, 0.0060f}, 0.0f},
        {"rectus_abdominis", MuscleArchitecture::ParallelStrap, 0.500f, 1.300f, 0.460f, 0.440f, 0.320f, 0.100f, 0.100f, 0.200f, {0.0280f, 0.0300f, 0.0080f}, {0.0360f, 0.0300f, 0.0080f}, 0.0f},
        {"obliques_external", MuscleArchitecture::Convergent, 0.520f, 1.380f, 0.380f, 0.360f, 0.000f, 0.100f, 0.100f, 0.300f, {0.0400f, 0.0400f, 0.0080f}, {0.0350f, 0.0400f, 0.0080f}, 0.0f},
        {"obliques_internal", MuscleArchitecture::Convergent, 0.480f, 1.300f, 0.400f, 0.380f, 0.000f, 0.100f, 0.100f, 0.250f, {0.0350f, 0.0350f, 0.0080f}, {0.0400f, 0.0400f, 0.0080f}, 0.0f},
        {"transversus_abdominis", MuscleArchitecture::ParallelStrap, 0.500f, 1.350f, 0.420f, 0.400f, 0.000f, 0.100f, 0.100f, 0.250f, {0.0400f, 0.0400f, 0.0080f}, {0.0400f, 0.0450f, 0.0080f}, 0.0f},
        {"gluteus_maximus", MuscleArchitecture::Convergent, 0.480f, 1.450f, 0.300f, 0.280f, 0.000f, 0.100f, 0.080f, 0.350f, {0.0550f, 0.0450f, 0.0100f}, {0.0350f, 0.0200f, 0.0080f}, 0.0f},
        {"gluteus_medius", MuscleArchitecture::Bipennate, 0.500f, 1.300f, 0.340f, 0.300f, 0.000f, 0.100f, 0.100f, 0.200f, {0.0350f, 0.0400f, 0.0080f}, {0.0200f, 0.0160f, 0.0080f}, 14.0f},
        {"gluteus_minimus", MuscleArchitecture::Unipennate, 0.520f, 1.250f, 0.380f, 0.340f, 0.000f, 0.120f, 0.120f, 0.100f, {0.0280f, 0.0350f, 0.0070f}, {0.0160f, 0.0140f, 0.0070f}, 12.0f},
        {"tensor_fasciae_latae", MuscleArchitecture::ParallelStrap, 0.340f, 1.200f, 0.440f, 0.400f, 0.000f, 0.100f, 0.240f, 0.150f, {0.0180f, 0.0200f, 0.0070f}, {0.0200f, 0.0450f, 0.0060f}, 0.0f},
        {"iliopsoas", MuscleArchitecture::Fusiform, 0.520f, 1.250f, 0.420f, 0.340f, 0.000f, 0.120f, 0.080f, 0.000f, {0.0280f, 0.0300f, 0.0080f}, {0.0200f, 0.0100f, 0.0070f}, 0.0f},
        {"pectineus", MuscleArchitecture::Convergent, 0.480f, 1.150f, 0.380f, 0.360f, 0.000f, 0.120f, 0.120f, 0.000f, {0.0220f, 0.0180f, 0.0060f}, {0.0160f, 0.0100f, 0.0060f}, 0.0f},
        {"piriformis", MuscleArchitecture::Convergent, 0.480f, 1.100f, 0.340f, 0.300f, 0.000f, 0.120f, 0.140f, 0.000f, {0.0350f, 0.0250f, 0.0060f}, {0.0100f, 0.0080f, 0.0060f}, 0.0f},
        {"obturator_internus", MuscleArchitecture::Unipennate, 0.460f, 1.150f, 0.380f, 0.340f, 0.000f, 0.100f, 0.180f, 0.100f, {0.0280f, 0.0250f, 0.0060f}, {0.0100f, 0.0080f, 0.0060f}, 10.0f},
        {"obturator_externus", MuscleArchitecture::Unipennate, 0.480f, 1.100f, 0.380f, 0.320f, 0.000f, 0.120f, 0.140f, 0.000f, {0.0220f, 0.0200f, 0.0060f}, {0.0100f, 0.0080f, 0.0060f}, 8.0f},
        {"quadratus_femoris", MuscleArchitecture::ParallelStrap, 0.500f, 1.120f, 0.400f, 0.380f, 0.000f, 0.120f, 0.120f, 0.000f, {0.0220f, 0.0250f, 0.0060f}, {0.0220f, 0.0140f, 0.0060f}, 0.0f},
        {"puborectalis", MuscleArchitecture::ParallelStrap, 0.500f, 1.050f, 0.420f, 0.380f, 0.000f, 0.100f, 0.100f, 0.050f, {0.0160f, 0.0100f, 0.0080f}, {0.0080f, 0.0060f, 0.0060f}, 0.0f},
        {"pubococcygeus", MuscleArchitecture::ParallelStrap, 0.500f, 1.100f, 0.380f, 0.340f, 0.000f, 0.100f, 0.100f, 0.050f, {0.0180f, 0.0120f, 0.0070f}, {0.0080f, 0.0060f, 0.0060f}, 0.0f},
        {"iliococcygeus", MuscleArchitecture::ParallelStrap, 0.480f, 1.100f, 0.360f, 0.300f, 0.000f, 0.100f, 0.120f, 0.100f, {0.0220f, 0.0160f, 0.0070f}, {0.0100f, 0.0080f, 0.0060f}, 0.0f},
        {"coccygeus", MuscleArchitecture::ParallelStrap, 0.460f, 1.050f, 0.340f, 0.300f, 0.000f, 0.100f, 0.120f, 0.060f, {0.0140f, 0.0100f, 0.0060f}, {0.0090f, 0.0080f, 0.0060f}, 0.0f},
        {"biceps_brachii", MuscleArchitecture::Fusiform, 0.540f, 1.100f, 0.380f, 0.300f, 0.000f, 0.060f, 0.220f, 0.000f, {0.0120f, 0.0100f, 0.0070f}, {0.0120f, 0.0060f, 0.0060f}, 0.0f},
        {"biceps_long_head", MuscleArchitecture::Fusiform, 0.540f, 1.180f, 0.300f, 0.320f, 0.000f, 0.120f, 0.100f, 0.000f, {0.0080f, 0.0080f, 0.0060f}, {0.0120f, 0.0080f, 0.0060f}, 0.0f},
        {"biceps_short_head", MuscleArchitecture::Fusiform, 0.520f, 1.180f, 0.320f, 0.320f, 0.000f, 0.100f, 0.100f, 0.000f, {0.0100f, 0.0060f, 0.0060f}, {0.0120f, 0.0080f, 0.0060f}, 0.0f},
        {"brachialis", MuscleArchitecture::Fusiform, 0.580f, 1.200f, 0.360f, 0.340f, 0.000f, 0.080f, 0.120f, 0.000f, {0.0350f, 0.0250f, 0.0080f}, {0.0280f, 0.0100f, 0.0070f}, 0.0f},
        {"coracobrachialis", MuscleArchitecture::Fusiform, 0.500f, 1.180f, 0.320f, 0.360f, 0.000f, 0.100f, 0.120f, 0.000f, {0.0080f, 0.0060f, 0.0050f}, {0.0240f, 0.0120f, 0.0060f}, 0.0f},
        {"triceps_long_head", MuscleArchitecture::Fusiform, 0.520f, 1.250f, 0.300f, 0.340f, 0.000f, 0.100f, 0.100f, 0.000f, {0.0080f, 0.0080f, 0.0060f}, {0.0100f, 0.0080f, 0.0060f}, 0.0f},
        {"triceps_lateral_head", MuscleArchitecture::Unipennate, 0.500f, 1.250f, 0.340f, 0.340f, 0.000f, 0.080f, 0.120f, 0.150f, {0.0350f, 0.0250f, 0.0080f}, {0.0100f, 0.0080f, 0.0060f}, 12.0f},
        {"triceps_medial_head", MuscleArchitecture::Unipennate, 0.560f, 1.150f, 0.360f, 0.340f, 0.000f, 0.100f, 0.140f, 0.100f, {0.0300f, 0.0350f, 0.0080f}, {0.0100f, 0.0080f, 0.0060f}, 10.0f},
        {"anconeus", MuscleArchitecture::Fusiform, 0.480f, 1.050f, 0.400f, 0.380f, 0.000f, 0.120f, 0.140f, 0.000f, {0.0120f, 0.0080f, 0.0050f}, {0.0180f, 0.0080f, 0.0050f}, 0.0f},
        {"teres_major", MuscleArchitecture::Convergent, 0.480f, 1.220f, 0.340f, 0.300f, 0.000f, 0.100f, 0.100f, 0.150f, {0.0200f, 0.0140f, 0.0060f}, {0.0160f, 0.0100f, 0.0060f}, 0.0f},
        {"teres_minor", MuscleArchitecture::Convergent, 0.500f, 1.150f, 0.340f, 0.300f, 0.000f, 0.100f, 0.160f, 0.100f, {0.0180f, 0.0120f, 0.0060f}, {0.0120f, 0.0080f, 0.0050f}, 0.0f},
        {"infraspinatus", MuscleArchitecture::Convergent, 0.480f, 1.280f, 0.300f, 0.300f, 0.000f, 0.100f, 0.140f, 0.250f, {0.0320f, 0.0300f, 0.0070f}, {0.0160f, 0.0100f, 0.0060f}, 0.0f},
        {"supraspinatus", MuscleArchitecture::Convergent, 0.460f, 1.180f, 0.320f, 0.300f, 0.000f, 0.100f, 0.160f, 0.200f, {0.0260f, 0.0120f, 0.0060f}, {0.0120f, 0.0080f, 0.0050f}, 0.0f},
        {"subscapularis", MuscleArchitecture::Multipennate, 0.480f, 1.300f, 0.300f, 0.320f, 0.000f, 0.100f, 0.120f, 0.300f, {0.0360f, 0.0320f, 0.0080f}, {0.0160f, 0.0100f, 0.0060f}, 14.0f},
        {"forearm_flexor_carpi_radialis", MuscleArchitecture::Fusiform, 0.580f, 1.150f, 0.280f, 0.340f, 0.000f, 0.140f, 0.280f, 0.000f, {0.0120f, 0.0080f, 0.0060f}, {0.0100f, 0.0080f, 0.0050f}, 0.0f},
        {"forearm_flexor_carpi_ulnaris", MuscleArchitecture::ParallelStrap, 0.520f, 1.120f, 0.340f, 0.340f, 0.000f, 0.140f, 0.300f, 0.100f, {0.0120f, 0.0080f, 0.0060f}, {0.0100f, 0.0080f, 0.0050f}, 0.0f},
        {"forearm_flexor_digitorum_superficialis", MuscleArchitecture::ParallelStrap, 0.460f, 1.220f, 0.280f, 0.320f, 0.000f, 0.140f, 0.320f, 0.150f, {0.0160f, 0.0100f, 0.0060f}, {0.0160f, 0.0100f, 0.0060f}, 0.0f},
        {"forearm_flexor_digitorum_profundus", MuscleArchitecture::ParallelStrap, 0.460f, 1.250f, 0.280f, 0.340f, 0.000f, 0.140f, 0.340f, 0.150f, {0.0180f, 0.0100f, 0.0060f}, {0.0180f, 0.0100f, 0.0060f}, 0.0f},
        {"forearm_flexor_pollicis_longus", MuscleArchitecture::Fusiform, 0.420f, 1.180f, 0.280f, 0.360f, 0.000f, 0.140f, 0.360f, 0.000f, {0.0140f, 0.0080f, 0.0060f}, {0.0100f, 0.0080f, 0.0050f}, 0.0f},
        {"pronator_teres", MuscleArchitecture::Fusiform, 0.440f, 1.100f, 0.320f, 0.340f, 0.000f, 0.120f, 0.180f, 0.000f, {0.0140f, 0.0080f, 0.0060f}, {0.0160f, 0.0100f, 0.0060f}, 0.0f},
        {"palmaris_longus", MuscleArchitecture::ParallelStrap, 0.400f, 1.050f, 0.340f, 0.300f, 0.000f, 0.140f, 0.420f, 0.000f, {0.0100f, 0.0060f, 0.0050f}, {0.0060f, 0.0050f, 0.0040f}, 0.0f},
        {"brachioradialis", MuscleArchitecture::Fusiform, 0.500f, 1.200f, 0.360f, 0.280f, 0.000f, 0.120f, 0.180f, 0.000f, {0.0180f, 0.0100f, 0.0060f}, {0.0100f, 0.0080f, 0.0050f}, 0.0f},
        {"forearm_extensor_carpi_radialis", MuscleArchitecture::ParallelStrap, 0.420f, 1.100f, 0.340f, 0.320f, 0.000f, 0.160f, 0.360f, 0.100f, {0.0100f, 0.0080f, 0.0050f}, {0.0080f, 0.0060f, 0.0050f}, 0.0f},
        {"forearm_extensor_carpi_radialis_longus", MuscleArchitecture::Fusiform, 0.480f, 1.120f, 0.320f, 0.320f, 0.000f, 0.140f, 0.300f, 0.000f, {0.0140f, 0.0100f, 0.0060f}, {0.0100f, 0.0070f, 0.0050f}, 0.0f},
        {"forearm_extensor_carpi_radialis_brevis", MuscleArchitecture::Fusiform, 0.520f, 1.120f, 0.340f, 0.300f, 0.000f, 0.140f, 0.300f, 0.000f, {0.0140f, 0.0100f, 0.0060f}, {0.0100f, 0.0070f, 0.0050f}, 0.0f},
        {"forearm_extensor_digitorum", MuscleArchitecture::Unipennate, 0.500f, 1.250f, 0.300f, 0.340f, 0.000f, 0.140f, 0.320f, 0.200f, {0.0180f, 0.0120f, 0.0060f}, {0.0160f, 0.0100f, 0.0060f}, 10.0f},
        {"forearm_extensor_carpi_ulnaris", MuscleArchitecture::ParallelStrap, 0.460f, 1.120f, 0.340f, 0.320f, 0.000f, 0.140f, 0.320f, 0.100f, {0.0140f, 0.0080f, 0.0060f}, {0.0100f, 0.0080f, 0.0050f}, 0.0f},
        {"forearm_extensor_digiti_minimi", MuscleArchitecture::ParallelStrap, 0.420f, 1.080f, 0.320f, 0.300f, 0.000f, 0.140f, 0.340f, 0.000f, {0.0100f, 0.0060f, 0.0050f}, {0.0080f, 0.0060f, 0.0040f}, 0.0f},
        {"supinator", MuscleArchitecture::Convergent, 0.450f, 1.120f, 0.340f, 0.340f, 0.000f, 0.120f, 0.140f, 0.150f, {0.0140f, 0.0080f, 0.0060f}, {0.0160f, 0.0100f, 0.0060f}, 0.0f},
        {"pronator_quadratus", MuscleArchitecture::ParallelStrap, 0.500f, 1.050f, 0.420f, 0.420f, 0.000f, 0.140f, 0.160f, 0.000f, {0.0120f, 0.0080f, 0.0040f}, {0.0140f, 0.0080f, 0.0040f}, 0.0f},
        {"forearm_extensor_pollicis_longus", MuscleArchitecture::Unipennate, 0.400f, 1.100f, 0.280f, 0.380f, 0.000f, 0.140f, 0.360f, 0.000f, {0.0140f, 0.0080f, 0.0060f}, {0.0100f, 0.0080f, 0.0050f}, 12.0f},
        {"forearm_extensor_pollicis_brevis", MuscleArchitecture::Unipennate, 0.440f, 1.100f, 0.300f, 0.360f, 0.000f, 0.140f, 0.340f, 0.000f, {0.0120f, 0.0080f, 0.0060f}, {0.0100f, 0.0080f, 0.0050f}, 12.0f},
        {"rectus_femoris", MuscleArchitecture::Bipennate, 0.520f, 1.220f, 0.340f, 0.300f, 0.000f, 0.100f, 0.200f, 0.200f, {0.0180f, 0.0120f, 0.0070f}, {0.0200f, 0.0120f, 0.0070f}, 12.0f},
        {"vastus_lateralis", MuscleArchitecture::Multipennate, 0.560f, 1.350f, 0.320f, 0.300f, 0.000f, 0.100f, 0.180f, 0.250f, {0.0300f, 0.0500f, 0.0080f}, {0.0240f, 0.0120f, 0.0070f}, 15.0f},
        {"vastus_medialis", MuscleArchitecture::Multipennate, 0.640f, 1.280f, 0.340f, 0.260f, 0.000f, 0.100f, 0.180f, 0.200f, {0.0300f, 0.0500f, 0.0080f}, {0.0220f, 0.0120f, 0.0070f}, 15.0f},
        {"vastus_intermedius", MuscleArchitecture::Unipennate, 0.540f, 1.250f, 0.340f, 0.300f, 0.000f, 0.100f, 0.160f, 0.200f, {0.0200f, 0.0400f, 0.0070f}, {0.0200f, 0.0120f, 0.0070f}, 12.0f},
        {"biceps_femoris", MuscleArchitecture::Fusiform, 0.480f, 1.300f, 0.280f, 0.280f, 0.000f, 0.100f, 0.160f, 0.150f, {0.0200f, 0.0180f, 0.0070f}, {0.0140f, 0.0100f, 0.0060f}, 0.0f},
        {"semitendinosus", MuscleArchitecture::Fusiform, 0.440f, 1.250f, 0.280f, 0.220f, 0.000f, 0.100f, 0.240f, 0.000f, {0.0200f, 0.0180f, 0.0070f}, {0.0100f, 0.0080f, 0.0050f}, 0.0f},
        {"semimembranosus", MuscleArchitecture::Convergent, 0.480f, 1.300f, 0.300f, 0.280f, 0.000f, 0.100f, 0.180f, 0.200f, {0.0220f, 0.0180f, 0.0070f}, {0.0140f, 0.0100f, 0.0060f}, 0.0f},
        {"adductor_longus", MuscleArchitecture::Convergent, 0.480f, 1.220f, 0.340f, 0.300f, 0.000f, 0.100f, 0.160f, 0.150f, {0.0160f, 0.0100f, 0.0060f}, {0.0200f, 0.0120f, 0.0060f}, 0.0f},
        {"adductor_brevis", MuscleArchitecture::Convergent, 0.480f, 1.150f, 0.360f, 0.320f, 0.000f, 0.120f, 0.160f, 0.100f, {0.0120f, 0.0080f, 0.0050f}, {0.0180f, 0.0100f, 0.0060f}, 0.0f},
        {"adductor_magnus", MuscleArchitecture::Convergent, 0.500f, 1.400f, 0.320f, 0.300f, 0.000f, 0.100f, 0.140f, 0.250f, {0.0240f, 0.0180f, 0.0070f}, {0.0280f, 0.0300f, 0.0070f}, 0.0f},
        {"sartorius", MuscleArchitecture::ParallelStrap, 0.420f, 1.080f, 0.540f, 0.380f, 0.000f, 0.080f, 0.160f, 0.100f, {0.0120f, 0.0100f, 0.0050f}, {0.0100f, 0.0080f, 0.0050f}, 0.0f},
        {"gracilis", MuscleArchitecture::ParallelStrap, 0.420f, 1.050f, 0.480f, 0.380f, 0.000f, 0.100f, 0.180f, 0.100f, {0.0100f, 0.0080f, 0.0050f}, {0.0080f, 0.0060f, 0.0050f}, 0.0f},
        {"tibialis_anterior", MuscleArchitecture::Fusiform, 0.500f, 1.180f, 0.340f, 0.260f, 0.000f, 0.100f, 0.320f, 0.000f, {0.0200f, 0.0180f, 0.0070f}, {0.0120f, 0.0080f, 0.0050f}, 0.0f},
        {"tibialis_posterior", MuscleArchitecture::Unipennate, 0.480f, 1.180f, 0.340f, 0.300f, 0.000f, 0.120f, 0.320f, 0.150f, {0.0180f, 0.0250f, 0.0070f}, {0.0120f, 0.0080f, 0.0050f}, 12.0f},
        {"gastrocnemius_medialis", MuscleArchitecture::Bipennate, 0.540f, 1.320f, 0.280f, 0.260f, 0.000f, 0.100f, 0.280f, 0.250f, {0.0220f, 0.0200f, 0.0070f}, {0.0140f, 0.0100f, 0.0060f}, 14.0f},
        {"gastrocnemius_lateralis", MuscleArchitecture::Bipennate, 0.520f, 1.300f, 0.280f, 0.260f, 0.000f, 0.100f, 0.280f, 0.250f, {0.0200f, 0.0200f, 0.0070f}, {0.0140f, 0.0100f, 0.0060f}, 14.0f},
        {"soleus", MuscleArchitecture::Multipennate, 0.500f, 1.400f, 0.300f, 0.240f, 0.000f, 0.100f, 0.300f, 0.350f, {0.0300f, 0.0350f, 0.0080f}, {0.0160f, 0.0100f, 0.0060f}, 18.0f},
        {"peroneus_longus", MuscleArchitecture::ParallelStrap, 0.400f, 1.100f, 0.280f, 0.220f, 0.000f, 0.100f, 0.400f, 0.000f, {0.0140f, 0.0180f, 0.0060f}, {0.0100f, 0.0080f, 0.0050f}, 0.0f},
        {"peroneus_brevis", MuscleArchitecture::ParallelStrap, 0.440f, 1.080f, 0.300f, 0.260f, 0.000f, 0.100f, 0.340f, 0.000f, {0.0120f, 0.0140f, 0.0060f}, {0.0080f, 0.0060f, 0.0040f}, 0.0f},
        {"extensor_digitorum_longus", MuscleArchitecture::Unipennate, 0.460f, 1.150f, 0.280f, 0.260f, 0.000f, 0.100f, 0.340f, 0.100f, {0.0160f, 0.0160f, 0.0060f}, {0.0120f, 0.0080f, 0.0050f}, 12.0f},
        {"extensor_hallucis_longus", MuscleArchitecture::Fusiform, 0.440f, 1.100f, 0.300f, 0.240f, 0.000f, 0.100f, 0.360f, 0.000f, {0.0120f, 0.0140f, 0.0060f}, {0.0080f, 0.0060f, 0.0040f}, 0.0f},
        {"flexor_digitorum_longus", MuscleArchitecture::Unipennate, 0.460f, 1.150f, 0.300f, 0.260f, 0.000f, 0.120f, 0.360f, 0.100f, {0.0140f, 0.0200f, 0.0060f}, {0.0120f, 0.0080f, 0.0050f}, 12.0f},
        {"flexor_hallucis_longus", MuscleArchitecture::Unipennate, 0.480f, 1.200f, 0.320f, 0.260f, 0.000f, 0.120f, 0.380f, 0.100f, {0.0160f, 0.0220f, 0.0060f}, {0.0100f, 0.0080f, 0.0050f}, 12.0f},
        {"diaphragm", MuscleArchitecture::Convergent, 0.480f, 1.500f, 0.420f, 0.400f, 0.000f, 0.100f, 0.100f, 0.450f, {0.0300f, 0.0200f, 0.0100f}, {0.0400f, 0.0100f, 0.0060f}, 0.0f},
        {"frontalis", MuscleArchitecture::ParallelStrap, 0.500f, 1.300f, 0.420f, 0.420f, 0.000f, 0.080f, 0.100f, 0.350f, {0.0250f, 0.0150f, 0.0060f}, {0.0200f, 0.0080f, 0.0060f}, 0.0f},
        {"temporalis", MuscleArchitecture::Convergent, 0.460f, 1.350f, 0.360f, 0.260f, 0.000f, 0.080f, 0.100f, 0.300f, {0.0350f, 0.0300f, 0.0060f}, {0.0120f, 0.0080f, 0.0050f}, 0.0f},
        {"orbicularis_oculi", MuscleArchitecture::Circular, 0.500f, 1.100f, 0.400f, 0.400f, 0.000f, 0.060f, 0.060f, 0.000f, {0.0200f, 0.0200f, 0.0050f}, {0.0140f, 0.0100f, 0.0050f}, 0.0f},
        {"zygomaticus_major", MuscleArchitecture::ParallelStrap, 0.480f, 1.080f, 0.400f, 0.340f, 0.000f, 0.080f, 0.100f, 0.100f, {0.0100f, 0.0080f, 0.0050f}, {0.0060f, 0.0060f, 0.0040f}, 0.0f},
        {"zygomaticus_minor", MuscleArchitecture::ParallelStrap, 0.480f, 1.050f, 0.420f, 0.340f, 0.000f, 0.080f, 0.100f, 0.100f, {0.0080f, 0.0060f, 0.0040f}, {0.0060f, 0.0060f, 0.0040f}, 0.0f},
        {"risorius", MuscleArchitecture::ParallelStrap, 0.480f, 1.050f, 0.440f, 0.360f, 0.000f, 0.080f, 0.100f, 0.000f, {0.0120f, 0.0080f, 0.0040f}, {0.0060f, 0.0060f, 0.0040f}, 0.0f},
        {"buccinator", MuscleArchitecture::Convergent, 0.480f, 1.250f, 0.360f, 0.320f, 0.000f, 0.100f, 0.120f, 0.300f, {0.0220f, 0.0140f, 0.0060f}, {0.0100f, 0.0080f, 0.0050f}, 0.0f},
        {"masseter", MuscleArchitecture::Multipennate, 0.520f, 1.200f, 0.320f, 0.300f, 0.000f, 0.080f, 0.100f, 0.200f, {0.0150f, 0.0100f, 0.0060f}, {0.0180f, 0.0100f, 0.0060f}, 10.0f},
        {"orbicularis_oris", MuscleArchitecture::Sphincter, 0.500f, 1.050f, 0.420f, 0.420f, 0.000f, 0.060f, 0.060f, 0.000f, {0.0100f, 0.0080f, 0.0040f}, {0.0080f, 0.0080f, 0.0040f}, 0.0f},
        {"mentalis", MuscleArchitecture::ParallelStrap, 0.500f, 1.050f, 0.400f, 0.400f, 0.000f, 0.080f, 0.100f, 0.000f, {0.0080f, 0.0060f, 0.0040f}, {0.0080f, 0.0060f, 0.0040f}, 0.0f},
        {"depressor_anguli_oris", MuscleArchitecture::ParallelStrap, 0.480f, 1.050f, 0.420f, 0.360f, 0.000f, 0.080f, 0.100f, 0.000f, {0.0100f, 0.0080f, 0.0040f}, {0.0060f, 0.0060f, 0.0040f}, 0.0f},
        {"nasalis", MuscleArchitecture::ParallelStrap, 0.480f, 1.080f, 0.400f, 0.400f, 0.000f, 0.080f, 0.080f, 0.000f, {0.0080f, 0.0060f, 0.0040f}, {0.0060f, 0.0060f, 0.0040f}, 0.0f},
        {"platysma", MuscleArchitecture::ParallelStrap, 0.440f, 1.300f, 0.400f, 0.320f, 0.000f, 0.080f, 0.100f, 0.350f, {0.0250f, 0.0200f, 0.0050f}, {0.0140f, 0.0100f, 0.0040f}, 0.0f},
        {"corrugator_supercilii", MuscleArchitecture::ParallelStrap, 0.500f, 1.100f, 0.300f, 0.280f, 0.000f, 0.060f, 0.080f, 0.000f, {0.0060f, 0.0040f, 0.0030f}, {0.0100f, 0.0040f, 0.0030f}, 0.0f},
        {"procerus", MuscleArchitecture::ParallelStrap, 0.500f, 1.000f, 0.280f, 0.320f, 0.000f, 0.060f, 0.080f, 0.000f, {0.0080f, 0.0040f, 0.0030f}, {0.0080f, 0.0040f, 0.0030f}, 0.0f},
        {"levator_labii_superioris", MuscleArchitecture::ParallelStrap, 0.500f, 1.150f, 0.340f, 0.300f, 0.000f, 0.080f, 0.100f, 0.000f, {0.0080f, 0.0060f, 0.0040f}, {0.0100f, 0.0060f, 0.0040f}, 0.0f},
        {"levator_labii_superioris_alaeque_nasi", MuscleArchitecture::ParallelStrap, 0.480f, 1.050f, 0.340f, 0.280f, 0.000f, 0.080f, 0.100f, 0.000f, {0.0060f, 0.0060f, 0.0040f}, {0.0080f, 0.0060f, 0.0040f}, 0.0f},
        {"levator_anguli_oris", MuscleArchitecture::ParallelStrap, 0.480f, 1.120f, 0.340f, 0.280f, 0.000f, 0.080f, 0.100f, 0.000f, {0.0080f, 0.0060f, 0.0040f}, {0.0060f, 0.0060f, 0.0040f}, 0.0f},
        {"depressor_labii_inferioris", MuscleArchitecture::ParallelStrap, 0.480f, 1.050f, 0.400f, 0.340f, 0.000f, 0.080f, 0.100f, 0.000f, {0.0080f, 0.0060f, 0.0040f}, {0.0060f, 0.0060f, 0.0040f}, 0.0f},
        {"occipitalis", MuscleArchitecture::ParallelStrap, 0.500f, 1.300f, 0.420f, 0.420f, 0.000f, 0.080f, 0.100f, 0.250f, {0.0250f, 0.0150f, 0.0060f}, {0.0250f, 0.0120f, 0.0060f}, 0.0f},
        {"pterygoideus_medialis", MuscleArchitecture::Unipennate, 0.500f, 1.150f, 0.360f, 0.320f, 0.000f, 0.080f, 0.100f, 0.100f, {0.0180f, 0.0120f, 0.0060f}, {0.0120f, 0.0080f, 0.0050f}, 12.0f},
        {"pterygoideus_lateralis", MuscleArchitecture::Unipennate, 0.480f, 1.120f, 0.340f, 0.300f, 0.000f, 0.080f, 0.100f, 0.050f, {0.0180f, 0.0120f, 0.0060f}, {0.0100f, 0.0080f, 0.0050f}, 10.0f},
        {"scalenus_anterior", MuscleArchitecture::ParallelStrap, 0.460f, 1.050f, 0.300f, 0.280f, 0.000f, 0.080f, 0.140f, 0.000f, {0.0120f, 0.0140f, 0.0050f}, {0.0140f, 0.0100f, 0.0050f}, 0.0f},
        {"scalenus_medius", MuscleArchitecture::ParallelStrap, 0.470f, 1.080f, 0.320f, 0.300f, 0.000f, 0.080f, 0.140f, 0.000f, {0.0140f, 0.0160f, 0.0050f}, {0.0160f, 0.0100f, 0.0050f}, 0.0f},
        {"scalenus_posterior", MuscleArchitecture::ParallelStrap, 0.480f, 1.000f, 0.300f, 0.280f, 0.000f, 0.080f, 0.140f, 0.000f, {0.0100f, 0.0120f, 0.0040f}, {0.0120f, 0.0100f, 0.0040f}, 0.0f},
        {"longus_capitis", MuscleArchitecture::ParallelStrap, 0.500f, 1.050f, 0.320f, 0.300f, 0.000f, 0.100f, 0.120f, 0.000f, {0.0100f, 0.0200f, 0.0050f}, {0.0120f, 0.0100f, 0.0050f}, 0.0f},
        {"longus_colli", MuscleArchitecture::ParallelStrap, 0.500f, 1.080f, 0.340f, 0.300f, 0.000f, 0.100f, 0.120f, 0.000f, {0.0080f, 0.0250f, 0.0040f}, {0.0100f, 0.0180f, 0.0040f}, 0.0f},
        {"splenius_capitis", MuscleArchitecture::Convergent, 0.520f, 1.200f, 0.340f, 0.300f, 0.000f, 0.080f, 0.100f, 0.100f, {0.0180f, 0.0250f, 0.0060f}, {0.0220f, 0.0140f, 0.0060f}, 0.0f},
        {"splenius_cervicis", MuscleArchitecture::Convergent, 0.520f, 1.120f, 0.340f, 0.300f, 0.000f, 0.080f, 0.100f, 0.080f, {0.0160f, 0.0220f, 0.0050f}, {0.0160f, 0.0120f, 0.0050f}, 0.0f},
        {"levator_scapulae", MuscleArchitecture::Convergent, 0.500f, 1.150f, 0.360f, 0.300f, 0.000f, 0.080f, 0.120f, 0.100f, {0.0140f, 0.0180f, 0.0060f}, {0.0240f, 0.0180f, 0.0060f}, 0.0f},
        {"digastricus", MuscleArchitecture::ParallelStrap, 0.460f, 1.000f, 0.320f, 0.300f, 0.000f, 0.180f, 0.220f, 0.000f, {0.0080f, 0.0080f, 0.0050f}, {0.0060f, 0.0060f, 0.0040f}, 0.0f},
        {"mylohyoideus", MuscleArchitecture::Convergent, 0.500f, 1.250f, 0.340f, 0.340f, 0.000f, 0.080f, 0.100f, 0.300f, {0.0240f, 0.0120f, 0.0060f}, {0.0140f, 0.0080f, 0.0040f}, 0.0f},
        {"geniohyoideus", MuscleArchitecture::ParallelStrap, 0.500f, 1.000f, 0.320f, 0.300f, 0.000f, 0.080f, 0.120f, 0.000f, {0.0080f, 0.0080f, 0.0040f}, {0.0080f, 0.0060f, 0.0040f}, 0.0f},
        {"stylohyoideus", MuscleArchitecture::ParallelStrap, 0.480f, 1.000f, 0.300f, 0.280f, 0.000f, 0.120f, 0.180f, 0.000f, {0.0060f, 0.0060f, 0.0040f}, {0.0060f, 0.0050f, 0.0040f}, 0.0f},
        {"sternohyoideus", MuscleArchitecture::ParallelStrap, 0.480f, 1.050f, 0.360f, 0.300f, 0.000f, 0.080f, 0.120f, 0.000f, {0.0120f, 0.0160f, 0.0050f}, {0.0100f, 0.0080f, 0.0040f}, 0.0f},
        {"omohyoideus", MuscleArchitecture::ParallelStrap, 0.460f, 1.020f, 0.320f, 0.280f, 0.000f, 0.100f, 0.160f, 0.000f, {0.0180f, 0.0160f, 0.0050f}, {0.0080f, 0.0060f, 0.0040f}, 0.0f},
        {"sternothyroideus", MuscleArchitecture::ParallelStrap, 0.480f, 1.050f, 0.340f, 0.300f, 0.000f, 0.080f, 0.120f, 0.000f, {0.0120f, 0.0160f, 0.0050f}, {0.0120f, 0.0080f, 0.0040f}, 0.0f},
        {"thyrohyoideus", MuscleArchitecture::ParallelStrap, 0.500f, 1.000f, 0.300f, 0.280f, 0.000f, 0.080f, 0.120f, 0.000f, {0.0080f, 0.0060f, 0.0040f}, {0.0080f, 0.0050f, 0.0040f}, 0.0f},
        {"subclavius", MuscleArchitecture::ParallelStrap, 0.500f, 1.050f, 0.340f, 0.300f, 0.000f, 0.100f, 0.140f, 0.000f, {0.0160f, 0.0100f, 0.0060f}, {0.0200f, 0.0080f, 0.0050f}, 0.0f},
        {"transversus_thoracis", MuscleArchitecture::Convergent, 0.480f, 1.300f, 0.320f, 0.300f, 0.000f, 0.080f, 0.100f, 0.350f, {0.0100f, 0.0300f, 0.0060f}, {0.0240f, 0.0200f, 0.0050f}, 0.0f},
        {"iliocostalis", MuscleArchitecture::ParallelStrap, 0.500f, 1.250f, 0.400f, 0.340f, 0.000f, 0.080f, 0.120f, 0.100f, {0.0200f, 0.0500f, 0.0060f}, {0.0240f, 0.0300f, 0.0060f}, 0.0f},
        {"longissimus", MuscleArchitecture::ParallelStrap, 0.500f, 1.300f, 0.420f, 0.340f, 0.000f, 0.080f, 0.100f, 0.100f, {0.0160f, 0.0600f, 0.0060f}, {0.0180f, 0.0400f, 0.0060f}, 0.0f},
        {"spinalis", MuscleArchitecture::ParallelStrap, 0.500f, 1.200f, 0.400f, 0.340f, 0.000f, 0.080f, 0.100f, 0.080f, {0.0100f, 0.0500f, 0.0050f}, {0.0100f, 0.0350f, 0.0050f}, 0.0f},
        {"rotatores", MuscleArchitecture::ParallelStrap, 0.450f, 0.900f, 0.320f, 0.300f, 0.000f, 0.080f, 0.100f, 0.000f, {0.0080f, 0.0300f, 0.0040f}, {0.0080f, 0.0200f, 0.0040f}, 0.0f},
        {"serratus_posterior_superior", MuscleArchitecture::Convergent, 0.480f, 1.200f, 0.360f, 0.320f, 0.000f, 0.080f, 0.100f, 0.220f, {0.0140f, 0.0300f, 0.0060f}, {0.0300f, 0.0200f, 0.0060f}, 0.0f},
        {"serratus_posterior_inferior", MuscleArchitecture::Convergent, 0.480f, 1.200f, 0.360f, 0.320f, 0.000f, 0.080f, 0.100f, 0.220f, {0.0160f, 0.0300f, 0.0060f}, {0.0300f, 0.0200f, 0.0060f}, 0.0f},
        {"extensor_indicis", MuscleArchitecture::ParallelStrap, 0.420f, 1.000f, 0.280f, 0.240f, 0.000f, 0.140f, 0.340f, 0.000f, {0.0100f, 0.0080f, 0.0050f}, {0.0080f, 0.0060f, 0.0040f}, 0.0f},
        {"abductor_pollicis_longus", MuscleArchitecture::Unipennate, 0.420f, 1.050f, 0.280f, 0.240f, 0.000f, 0.140f, 0.340f, 0.000f, {0.0140f, 0.0100f, 0.0060f}, {0.0100f, 0.0080f, 0.0050f}, 10.0f},
        {"abductor_pollicis_brevis", MuscleArchitecture::Fusiform, 0.520f, 1.120f, 0.360f, 0.320f, 0.000f, 0.100f, 0.120f, 0.000f, {0.0100f, 0.0100f, 0.0060f}, {0.0080f, 0.0060f, 0.0050f}, 0.0f},
        {"flexor_pollicis_brevis", MuscleArchitecture::Fusiform, 0.520f, 1.080f, 0.340f, 0.300f, 0.000f, 0.120f, 0.160f, 0.000f, {0.0100f, 0.0080f, 0.0050f}, {0.0080f, 0.0060f, 0.0040f}, 0.0f},
        {"opponens_pollicis", MuscleArchitecture::ParallelStrap, 0.500f, 1.100f, 0.320f, 0.300f, 0.000f, 0.100f, 0.140f, 0.000f, {0.0080f, 0.0100f, 0.0050f}, {0.0100f, 0.0080f, 0.0040f}, 0.0f},
        {"adductor_pollicis", MuscleArchitecture::Convergent, 0.500f, 1.200f, 0.340f, 0.300f, 0.000f, 0.100f, 0.140f, 0.150f, {0.0120f, 0.0120f, 0.0050f}, {0.0100f, 0.0080f, 0.0040f}, 0.0f},
        {"abductor_digiti_minimi", MuscleArchitecture::Fusiform, 0.520f, 1.080f, 0.340f, 0.300f, 0.000f, 0.100f, 0.140f, 0.000f, {0.0100f, 0.0100f, 0.0050f}, {0.0080f, 0.0060f, 0.0040f}, 0.0f},
        {"flexor_digiti_minimi_brevis", MuscleArchitecture::Fusiform, 0.520f, 1.050f, 0.320f, 0.280f, 0.000f, 0.120f, 0.160f, 0.000f, {0.0080f, 0.0080f, 0.0040f}, {0.0060f, 0.0050f, 0.0040f}, 0.0f},
        {"opponens_digiti_minimi", MuscleArchitecture::ParallelStrap, 0.500f, 1.050f, 0.320f, 0.300f, 0.000f, 0.100f, 0.140f, 0.000f, {0.0080f, 0.0080f, 0.0040f}, {0.0080f, 0.0060f, 0.0040f}, 0.0f},
        {"lumbrical_1", MuscleArchitecture::Fusiform, 0.450f, 1.000f, 0.300f, 0.280f, 0.000f, 0.100f, 0.200f, 0.000f, {0.0060f, 0.0080f, 0.0040f}, {0.0050f, 0.0050f, 0.0030f}, 0.0f},
        {"lumbrical_2", MuscleArchitecture::Fusiform, 0.450f, 1.000f, 0.300f, 0.280f, 0.000f, 0.100f, 0.200f, 0.000f, {0.0060f, 0.0080f, 0.0040f}, {0.0050f, 0.0050f, 0.0030f}, 0.0f},
        {"lumbrical_3", MuscleArchitecture::Fusiform, 0.450f, 1.000f, 0.300f, 0.280f, 0.000f, 0.100f, 0.200f, 0.000f, {0.0060f, 0.0080f, 0.0040f}, {0.0050f, 0.0050f, 0.0030f}, 0.0f},
        {"lumbrical_4", MuscleArchitecture::Fusiform, 0.450f, 1.000f, 0.300f, 0.280f, 0.000f, 0.100f, 0.200f, 0.000f, {0.0060f, 0.0080f, 0.0040f}, {0.0050f, 0.0050f, 0.0030f}, 0.0f},
        {"dorsal_interossei_1", MuscleArchitecture::Bipennate, 0.500f, 1.020f, 0.320f, 0.300f, 0.000f, 0.120f, 0.180f, 0.000f, {0.0080f, 0.0080f, 0.0040f}, {0.0060f, 0.0050f, 0.0030f}, 12.0f},
        {"dorsal_interossei_2", MuscleArchitecture::Bipennate, 0.500f, 1.020f, 0.320f, 0.300f, 0.000f, 0.120f, 0.180f, 0.000f, {0.0080f, 0.0080f, 0.0040f}, {0.0060f, 0.0050f, 0.0030f}, 12.0f},
        {"dorsal_interossei_3", MuscleArchitecture::Bipennate, 0.500f, 1.020f, 0.320f, 0.300f, 0.000f, 0.120f, 0.180f, 0.000f, {0.0080f, 0.0080f, 0.0040f}, {0.0060f, 0.0050f, 0.0030f}, 12.0f},
        {"dorsal_interossei_4", MuscleArchitecture::Bipennate, 0.500f, 1.020f, 0.320f, 0.300f, 0.000f, 0.120f, 0.180f, 0.000f, {0.0080f, 0.0080f, 0.0040f}, {0.0060f, 0.0050f, 0.0030f}, 12.0f},
        {"palmar_interossei_1", MuscleArchitecture::Unipennate, 0.480f, 1.000f, 0.300f, 0.280f, 0.000f, 0.120f, 0.180f, 0.000f, {0.0060f, 0.0080f, 0.0040f}, {0.0050f, 0.0050f, 0.0030f}, 8.0f},
        {"palmar_interossei_2", MuscleArchitecture::Unipennate, 0.480f, 1.000f, 0.300f, 0.280f, 0.000f, 0.120f, 0.180f, 0.000f, {0.0060f, 0.0080f, 0.0040f}, {0.0050f, 0.0050f, 0.0030f}, 8.0f},
        {"palmar_interossei_3", MuscleArchitecture::Unipennate, 0.480f, 1.000f, 0.300f, 0.280f, 0.000f, 0.120f, 0.180f, 0.000f, {0.0060f, 0.0080f, 0.0040f}, {0.0050f, 0.0050f, 0.0030f}, 8.0f},
        {"pyramidalis", MuscleArchitecture::ParallelStrap, 0.420f, 1.100f, 0.340f, 0.280f, 0.000f, 0.080f, 0.120f, 0.100f, {0.0120f, 0.0140f, 0.0050f}, {0.0160f, 0.0100f, 0.0050f}, 0.0f},
        {"psoas_major", MuscleArchitecture::Fusiform, 0.520f, 1.200f, 0.380f, 0.320f, 0.000f, 0.080f, 0.140f, 0.000f, {0.0160f, 0.0360f, 0.0060f}, {0.0140f, 0.0100f, 0.0060f}, 0.0f},
        {"iliacus", MuscleArchitecture::Convergent, 0.500f, 1.200f, 0.380f, 0.320f, 0.000f, 0.080f, 0.120f, 0.200f, {0.0360f, 0.0350f, 0.0060f}, {0.0140f, 0.0100f, 0.0060f}, 0.0f},
        {"gemellus_superior", MuscleArchitecture::ParallelStrap, 0.480f, 0.950f, 0.320f, 0.300f, 0.000f, 0.100f, 0.140f, 0.000f, {0.0100f, 0.0080f, 0.0040f}, {0.0060f, 0.0050f, 0.0040f}, 0.0f},
        {"gemellus_inferior", MuscleArchitecture::ParallelStrap, 0.480f, 0.950f, 0.320f, 0.300f, 0.000f, 0.100f, 0.140f, 0.000f, {0.0100f, 0.0080f, 0.0040f}, {0.0060f, 0.0050f, 0.0040f}, 0.0f},
        {"biceps_femoris_long_head", MuscleArchitecture::Fusiform, 0.480f, 1.300f, 0.300f, 0.280f, 0.000f, 0.100f, 0.180f, 0.080f, {0.0200f, 0.0200f, 0.0070f}, {0.0120f, 0.0100f, 0.0060f}, 0.0f},
        {"biceps_femoris_short_head", MuscleArchitecture::Fusiform, 0.520f, 1.150f, 0.320f, 0.280f, 0.000f, 0.100f, 0.180f, 0.000f, {0.0260f, 0.0400f, 0.0070f}, {0.0120f, 0.0100f, 0.0060f}, 0.0f},
        {"popliteus", MuscleArchitecture::Convergent, 0.480f, 1.150f, 0.340f, 0.300f, 0.000f, 0.100f, 0.140f, 0.250f, {0.0220f, 0.0220f, 0.0060f}, {0.0240f, 0.0140f, 0.0060f}, 0.0f},
        {"articularis_genus", MuscleArchitecture::ParallelStrap, 0.500f, 1.100f, 0.340f, 0.320f, 0.000f, 0.100f, 0.140f, 0.100f, {0.0120f, 0.0350f, 0.0050f}, {0.0140f, 0.0100f, 0.0050f}, 0.0f},
        {"plantaris", MuscleArchitecture::Fusiform, 0.400f, 1.000f, 0.280f, 0.240f, 0.000f, 0.120f, 0.460f, 0.000f, {0.0100f, 0.0140f, 0.0050f}, {0.0080f, 0.0060f, 0.0040f}, 0.0f},
        {"extensor_digitorum_brevis", MuscleArchitecture::ParallelStrap, 0.500f, 1.100f, 0.340f, 0.300f, 0.000f, 0.080f, 0.160f, 0.000f, {0.0120f, 0.0100f, 0.0050f}, {0.0120f, 0.0080f, 0.0050f}, 0.0f},
        {"extensor_hallucis_brevis", MuscleArchitecture::ParallelStrap, 0.500f, 1.050f, 0.320f, 0.280f, 0.000f, 0.080f, 0.160f, 0.000f, {0.0100f, 0.0100f, 0.0050f}, {0.0100f, 0.0080f, 0.0050f}, 0.0f},
        {"abductor_hallucis", MuscleArchitecture::Fusiform, 0.500f, 1.150f, 0.360f, 0.300f, 0.000f, 0.100f, 0.160f, 0.000f, {0.0120f, 0.0100f, 0.0050f}, {0.0100f, 0.0080f, 0.0050f}, 0.0f},
        {"flexor_digitorum_brevis", MuscleArchitecture::Fusiform, 0.480f, 1.150f, 0.340f, 0.300f, 0.000f, 0.100f, 0.160f, 0.000f, {0.0120f, 0.0100f, 0.0050f}, {0.0120f, 0.0080f, 0.0050f}, 0.0f},
        {"abductor_digiti_minimi_pedis", MuscleArchitecture::Fusiform, 0.500f, 1.100f, 0.340f, 0.300f, 0.000f, 0.100f, 0.160f, 0.000f, {0.0100f, 0.0100f, 0.0050f}, {0.0080f, 0.0080f, 0.0040f}, 0.0f},
        {"quadratus_plantae", MuscleArchitecture::Convergent, 0.480f, 1.150f, 0.340f, 0.300f, 0.000f, 0.100f, 0.160f, 0.150f, {0.0120f, 0.0100f, 0.0050f}, {0.0140f, 0.0080f, 0.0050f}, 0.0f},
        {"lumbricals_pedis", MuscleArchitecture::Fusiform, 0.450f, 1.000f, 0.300f, 0.280f, 0.000f, 0.100f, 0.200f, 0.000f, {0.0140f, 0.0100f, 0.0040f}, {0.0100f, 0.0060f, 0.0040f}, 0.0f},
        {"flexor_hallucis_brevis", MuscleArchitecture::Fusiform, 0.500f, 1.100f, 0.340f, 0.300f, 0.000f, 0.100f, 0.160f, 0.000f, {0.0100f, 0.0100f, 0.0050f}, {0.0080f, 0.0080f, 0.0040f}, 0.0f},
        {"adductor_hallucis", MuscleArchitecture::Convergent, 0.480f, 1.180f, 0.340f, 0.300f, 0.000f, 0.100f, 0.160f, 0.100f, {0.0120f, 0.0120f, 0.0050f}, {0.0100f, 0.0080f, 0.0040f}, 0.0f},
        {"flexor_digiti_minimi_brevis_pedis", MuscleArchitecture::Fusiform, 0.500f, 1.050f, 0.320f, 0.280f, 0.000f, 0.100f, 0.160f, 0.000f, {0.0100f, 0.0100f, 0.0040f}, {0.0080f, 0.0060f, 0.0040f}, 0.0f},
        {"plantar_interossei", MuscleArchitecture::Unipennate, 0.480f, 1.000f, 0.300f, 0.280f, 0.000f, 0.120f, 0.180f, 0.000f, {0.0120f, 0.0100f, 0.0040f}, {0.0080f, 0.0060f, 0.0040f}, 10.0f},
        {"dorsal_interossei_pedis", MuscleArchitecture::Bipennate, 0.480f, 1.000f, 0.300f, 0.280f, 0.000f, 0.120f, 0.180f, 0.000f, {0.0120f, 0.0100f, 0.0040f}, {0.0080f, 0.0060f, 0.0040f}, 12.0f},
    };
    return specs;
}

const MuscleMorphologySpec* findMorphologySpec(const std::string& base) {
    for (const MuscleMorphologySpec& spec : morphologySpecs()) {
        if (base == spec.id) return &spec;
    }
    return nullptr;
}

struct MuscleAnatomySpec {
    const char* id;
    MuscleCompartment compartment;
    MuscleAttachmentType originAttachment;
    MuscleAttachmentType insertionAttachment;
    const char* functionalRole;
    const char* associatedJoints;
    const char* deformationBehavior;
    const char* neighbors;
};

const std::vector<MuscleAnatomySpec>& anatomySpecs() {
    static const std::vector<MuscleAnatomySpec> specs = {
        {"pectoralis_major", MuscleCompartment::Pectoral, MuscleAttachmentType::Mixed, MuscleAttachmentType::Tendon, "Adducts, medially rotates and extends the humerus as the distal pectoralis fan", "glenohumeral and sternoclavicular joints", "Convergent belly shortens up to 58% peak profile; proximal 10% / distal 8% tendon zones stay bone-fixed; 55% aponeurotic cover; origin/insertion frames blend along route", "pectoralis_minor,pectoralis_major_clavicular,pectoralis_major_sternocostal,pectoralis_major_abdominal"},
        {"pectoralis_minor", MuscleCompartment::Pectoral, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Stabilises the scapula against the thoracic cage; assists inspiration", "glenohumeral and sternoclavicular joints", "Convergent belly shortens up to 55% peak profile; proximal 12% / distal 14% tendon zones stay bone-fixed; 25% aponeurotic cover; origin/insertion frames blend along route", "pectoralis_major,pectoralis_major_clavicular,pectoralis_major_sternocostal,pectoralis_major_abdominal"},
        {"deltoid_anterior", MuscleCompartment::Shoulder, MuscleAttachmentType::Mixed, MuscleAttachmentType::Tendon, "Flexes and medially rotates the humerus", "glenohumeral and scapulothoracic articulations", "Fusiform belly shortens up to 50% peak profile; proximal 8% / distal 10% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "deltoid_lateral,deltoid_posterior,teres_major"},
        {"deltoid_lateral", MuscleCompartment::Shoulder, MuscleAttachmentType::Mixed, MuscleAttachmentType::Tendon, "Abducts the humerus through the middle range", "glenohumeral and scapulothoracic articulations", "Multipennate belly shortens up to 48% peak profile; proximal 6% / distal 10% tendon zones stay bone-fixed; 35% aponeurotic cover; origin/insertion frames blend along route", "deltoid_anterior,deltoid_posterior,teres_major"},
        {"deltoid_posterior", MuscleCompartment::Shoulder, MuscleAttachmentType::Mixed, MuscleAttachmentType::Tendon, "Extends and laterally rotates the humerus", "glenohumeral and scapulothoracic articulations", "Unipennate belly shortens up to 46% peak profile; proximal 8% / distal 10% tendon zones stay bone-fixed; 10% aponeurotic cover; origin/insertion frames blend along route", "deltoid_anterior,deltoid_lateral,teres_major"},
        {"trapezius", MuscleCompartment::SuperficialBack, MuscleAttachmentType::Aponeurosis, MuscleAttachmentType::DirectMuscular, "Elevates and upwardly rotates the scapula", "scapulothoracic, glenohumeral and vertebral joints", "Convergent belly shortens up to 52% peak profile; proximal 8% / distal 8% tendon zones stay bone-fixed; 45% aponeurotic cover; origin/insertion frames blend along route", "trapezius_transversus,trapezius_ascendens,latissimus_dorsi"},
        {"trapezius_transversus", MuscleCompartment::SuperficialBack, MuscleAttachmentType::Aponeurosis, MuscleAttachmentType::DirectMuscular, "Retracts the scapula toward the midline", "scapulothoracic, glenohumeral and vertebral joints", "Convergent belly shortens up to 50% peak profile; proximal 8% / distal 8% tendon zones stay bone-fixed; 40% aponeurotic cover; origin/insertion frames blend along route", "trapezius,trapezius_ascendens,latissimus_dorsi"},
        {"trapezius_ascendens", MuscleCompartment::SuperficialBack, MuscleAttachmentType::Aponeurosis, MuscleAttachmentType::DirectMuscular, "Depresses the medial scapula and stabilises the thoracic spine", "scapulothoracic, glenohumeral and vertebral joints", "Convergent belly shortens up to 54% peak profile; proximal 10% / distal 8% tendon zones stay bone-fixed; 35% aponeurotic cover; origin/insertion frames blend along route", "trapezius,trapezius_transversus,latissimus_dorsi"},
        {"latissimus_dorsi", MuscleCompartment::SuperficialBack, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Aponeurosis, "Extends, adducts and medially rotates the humerus", "scapulothoracic, glenohumeral and vertebral joints", "Convergent belly shortens up to 46% peak profile; proximal 12% / distal 6% tendon zones stay bone-fixed; 55% aponeurotic cover; origin/insertion frames blend along route", "trapezius,trapezius_transversus,trapezius_ascendens"},
        {"rhomboids", MuscleCompartment::IntermediateBack, MuscleAttachmentType::Aponeurosis, MuscleAttachmentType::DirectMuscular, "Retracts and stabilises the scapula as a deep aponeurotic sheet", "scapulothoracic and costovertebral joints", "ParallelStrap belly shortens up to 50% peak profile; proximal 10% / distal 12% tendon zones stay bone-fixed; 15% aponeurotic cover; origin/insertion frames blend along route", "rhomboid_major,rhomboid_minor,serratus_posterior_superior,serratus_posterior_inferior"},
        {"serratus_anterior", MuscleCompartment::ThoracicWall, MuscleAttachmentType::Aponeurosis, MuscleAttachmentType::Tendon, "Protracts the scapula and holds its medial border to the rib cage", "costovertebral and sternocostal joints", "Convergent belly shortens up to 45% peak profile; proximal 10% / distal 12% tendon zones stay bone-fixed; 20% aponeurotic cover; origin/insertion frames blend along route", "intercostales_externi,intercostales_interni,subclavius,transversus_thoracis"},
        {"intercostales_externi", MuscleCompartment::ThoracicWall, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Elevates the ribs during inspiration", "costovertebral and sternocostal joints", "ParallelStrap belly shortens up to 50% peak profile; proximal 10% / distal 10% tendon zones stay bone-fixed; 25% aponeurotic cover; origin/insertion frames blend along route", "serratus_anterior,intercostales_interni,subclavius,transversus_thoracis"},
        {"intercostales_interni", MuscleCompartment::ThoracicWall, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Depresses the ribs during forced expiration", "costovertebral and sternocostal joints", "ParallelStrap belly shortens up to 50% peak profile; proximal 10% / distal 10% tendon zones stay bone-fixed; 20% aponeurotic cover; origin/insertion frames blend along route", "serratus_anterior,intercostales_externi,subclavius,transversus_thoracis"},
        {"erector_spinae", MuscleCompartment::DeepBack, MuscleAttachmentType::Aponeurosis, MuscleAttachmentType::DirectMuscular, "Extends the vertebral column as the common thoracolumbar mass", "intervertebral, costovertebral and sacroiliac joints", "ParallelStrap belly shortens up to 50% peak profile; proximal 10% / distal 12% tendon zones stay bone-fixed; 15% aponeurotic cover; origin/insertion frames blend along route", "multifidus,iliocostalis,longissimus,spinalis"},
        {"rectus_abdominis", MuscleCompartment::AnteriorAbdominal, MuscleAttachmentType::Tendon, MuscleAttachmentType::Tendon, "Flexes the trunk and compresses the abdomen", "thoracolumbar spine, pelvic ring and pubic symphysis", "ParallelStrap belly shortens up to 50% peak profile; proximal 10% / distal 10% tendon zones stay bone-fixed; 20% aponeurotic cover; origin/insertion frames blend along route", "pyramidalis"},
        {"obliques_external", MuscleCompartment::LateralAbdominal, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Aponeurosis, "Rotates and laterally flexes the trunk; compresses the abdomen", "thoracolumbar spine, ribs and pelvic ring", "Convergent belly shortens up to 52% peak profile; proximal 10% / distal 10% tendon zones stay bone-fixed; 30% aponeurotic cover; origin/insertion frames blend along route", "obliques_internal,transversus_abdominis"},
        {"obliques_internal", MuscleCompartment::LateralAbdominal, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Aponeurosis, "Rotates and laterally flexes the trunk; supports the abdominal wall", "thoracolumbar spine, ribs and pelvic ring", "Convergent belly shortens up to 48% peak profile; proximal 10% / distal 10% tendon zones stay bone-fixed; 25% aponeurotic cover; origin/insertion frames blend along route", "obliques_external,transversus_abdominis"},
        {"transversus_abdominis", MuscleCompartment::LateralAbdominal, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Aponeurosis, "Warps the abdominal wall inward and increases intra-abdominal pressure", "thoracolumbar spine, ribs and pelvic ring", "ParallelStrap belly shortens up to 50% peak profile; proximal 10% / distal 10% tendon zones stay bone-fixed; 25% aponeurotic cover; origin/insertion frames blend along route", "obliques_external,obliques_internal"},
        {"gluteus_maximus", MuscleCompartment::Gluteal, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Aponeurosis, "Extends and laterally rotates the hip", "sacroiliac, hip and knee (iliotibial) joints", "Convergent belly shortens up to 48% peak profile; proximal 10% / distal 8% tendon zones stay bone-fixed; 35% aponeurotic cover; origin/insertion frames blend along route", "tensor_fasciae_latae"},
        {"gluteus_medius", MuscleCompartment::DeepGluteal, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Abducts and medially rotates the hip; stabilises the pelvis", "sacroiliac and hip joints", "Bipennate belly shortens up to 50% peak profile; proximal 10% / distal 10% tendon zones stay bone-fixed; 20% aponeurotic cover; origin/insertion frames blend along route", "gluteus_minimus,piriformis,obturator_internus,obturator_externus"},
        {"gluteus_minimus", MuscleCompartment::DeepGluteal, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Abducts and medially rotates the hip; stabilises the femoral head", "sacroiliac and hip joints", "Unipennate belly shortens up to 52% peak profile; proximal 12% / distal 12% tendon zones stay bone-fixed; 10% aponeurotic cover; origin/insertion frames blend along route", "gluteus_medius,piriformis,obturator_internus,obturator_externus"},
        {"piriformis", MuscleCompartment::DeepGluteal, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Laterally rotates the extended hip and abducts the flexed hip", "sacroiliac and hip joints", "Convergent belly shortens up to 48% peak profile; proximal 12% / distal 14% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "gluteus_medius,gluteus_minimus,obturator_internus,obturator_externus"},
        {"obturator_internus", MuscleCompartment::DeepGluteal, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Laterally rotates the hip and stabilises the femoral head", "sacroiliac and hip joints", "Unipennate belly shortens up to 46% peak profile; proximal 10% / distal 18% tendon zones stay bone-fixed; 10% aponeurotic cover; origin/insertion frames blend along route", "gluteus_medius,gluteus_minimus,piriformis,obturator_externus"},
        {"obturator_externus", MuscleCompartment::DeepGluteal, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Laterally rotates and adducts the hip", "sacroiliac and hip joints", "Unipennate belly shortens up to 48% peak profile; proximal 12% / distal 14% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "gluteus_medius,gluteus_minimus,piriformis,obturator_internus"},
        {"quadratus_femoris", MuscleCompartment::DeepGluteal, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Laterally rotates and stabilises the hip", "sacroiliac and hip joints", "ParallelStrap belly shortens up to 50% peak profile; proximal 12% / distal 12% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "gluteus_medius,gluteus_minimus,piriformis,obturator_internus"},
        {"biceps_brachii", MuscleCompartment::AnteriorArm, MuscleAttachmentType::Tendon, MuscleAttachmentType::DirectMuscular, "Flexes the elbow and supinates the forearm as the distal belly", "glenohumeral, humeroulnar and proximal radioulnar joints", "Fusiform belly shortens up to 54% peak profile; proximal 6% / distal 22% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "brachialis,biceps_long_head,biceps_short_head,coracobrachialis"},
        {"brachialis", MuscleCompartment::AnteriorArm, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Flexes the elbow independent of forearm rotation", "glenohumeral, humeroulnar and proximal radioulnar joints", "Fusiform belly shortens up to 58% peak profile; proximal 8% / distal 12% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "biceps_brachii,biceps_long_head,biceps_short_head,coracobrachialis"},
        {"triceps_long_head", MuscleCompartment::PosteriorArm, MuscleAttachmentType::Tendon, MuscleAttachmentType::DirectMuscular, "Extends the elbow and extends the shoulder from the infraglenoid tubercle", "glenohumeral, humeroulnar and humeroradial joints", "Fusiform belly shortens up to 52% peak profile; proximal 10% / distal 10% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "triceps_lateral_head,triceps_medial_head,anconeus"},
        {"triceps_lateral_head", MuscleCompartment::PosteriorArm, MuscleAttachmentType::Tendon, MuscleAttachmentType::DirectMuscular, "Extends the elbow from the lateral humeral shaft", "glenohumeral, humeroulnar and humeroradial joints", "Unipennate belly shortens up to 50% peak profile; proximal 8% / distal 12% tendon zones stay bone-fixed; 15% aponeurotic cover; origin/insertion frames blend along route", "triceps_long_head,triceps_medial_head,anconeus"},
        {"triceps_medial_head", MuscleCompartment::PosteriorArm, MuscleAttachmentType::Tendon, MuscleAttachmentType::DirectMuscular, "Extends the elbow as the deep medial triceps head", "glenohumeral, humeroulnar and humeroradial joints", "Unipennate belly shortens up to 56% peak profile; proximal 10% / distal 14% tendon zones stay bone-fixed; 10% aponeurotic cover; origin/insertion frames blend along route", "triceps_long_head,triceps_lateral_head,anconeus"},
        {"anconeus", MuscleCompartment::PosteriorArm, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Assists elbow extension and stabilises the ulna", "glenohumeral, humeroulnar and humeroradial joints", "Fusiform belly shortens up to 48% peak profile; proximal 12% / distal 14% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "triceps_long_head,triceps_lateral_head,triceps_medial_head"},
        {"forearm_flexor_carpi_radialis", MuscleCompartment::AnteriorForearmSuperficial, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Flexes and abducts the wrist", "elbow, proximal/distal radioulnar and wrist joints", "Fusiform belly shortens up to 58% peak profile; proximal 14% / distal 28% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "forearm_flexor_carpi_ulnaris,forearm_flexor_digitorum_superficialis,pronator_teres,palmaris_longus"},
        {"forearm_flexor_carpi_ulnaris", MuscleCompartment::AnteriorForearmSuperficial, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Flexes and adducts the wrist", "elbow, proximal/distal radioulnar and wrist joints", "ParallelStrap belly shortens up to 52% peak profile; proximal 14% / distal 30% tendon zones stay bone-fixed; 10% aponeurotic cover; origin/insertion frames blend along route", "forearm_flexor_carpi_radialis,forearm_flexor_digitorum_superficialis,pronator_teres,palmaris_longus"},
        {"forearm_flexor_digitorum_superficialis", MuscleCompartment::AnteriorForearmSuperficial, MuscleAttachmentType::Tendon, MuscleAttachmentType::DirectMuscular, "Flexes the proximal interphalangeal joints and wrist", "elbow, proximal/distal radioulnar and wrist joints", "ParallelStrap belly shortens up to 46% peak profile; proximal 14% / distal 32% tendon zones stay bone-fixed; 15% aponeurotic cover; origin/insertion frames blend along route", "forearm_flexor_carpi_radialis,forearm_flexor_carpi_ulnaris,pronator_teres,palmaris_longus"},
        {"forearm_extensor_carpi_radialis", MuscleCompartment::PosteriorForearmDeep, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Assists wrist extension as the deep radial extensor slip", "elbow, radioulnar, wrist and carpometacarpal joints", "ParallelStrap belly shortens up to 42% peak profile; proximal 16% / distal 36% tendon zones stay bone-fixed; 10% aponeurotic cover; origin/insertion frames blend along route", "forearm_extensor_pollicis_longus,forearm_extensor_pollicis_brevis,supinator,extensor_indicis"},
        {"forearm_extensor_digitorum", MuscleCompartment::PosteriorForearmSuperficial, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Extends the medial four fingers and wrist", "elbow, radioulnar and wrist joints", "Unipennate belly shortens up to 50% peak profile; proximal 14% / distal 32% tendon zones stay bone-fixed; 20% aponeurotic cover; origin/insertion frames blend along route", "forearm_extensor_carpi_ulnaris,forearm_extensor_carpi_radialis_longus,forearm_extensor_carpi_radialis_brevis,forearm_extensor_digiti_minimi"},
        {"forearm_extensor_carpi_ulnaris", MuscleCompartment::PosteriorForearmSuperficial, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Extends and adducts the wrist", "elbow, radioulnar and wrist joints", "ParallelStrap belly shortens up to 46% peak profile; proximal 14% / distal 32% tendon zones stay bone-fixed; 10% aponeurotic cover; origin/insertion frames blend along route", "forearm_extensor_digitorum,forearm_extensor_carpi_radialis_longus,forearm_extensor_carpi_radialis_brevis,forearm_extensor_digiti_minimi"},
        {"brachioradialis", MuscleCompartment::LateralForearm, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Flexes the elbow in the mid-prone position", "humeroradial, humeroulnar and radioulnar joints", "Fusiform belly shortens up to 50% peak profile; proximal 12% / distal 18% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "diaphragm"},
        {"tensor_fasciae_latae", MuscleCompartment::Gluteal, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Tenses the iliotibial tract and assists hip flexion and abduction", "sacroiliac, hip and knee (iliotibial) joints", "ParallelStrap belly shortens up to 34% peak profile; proximal 10% / distal 24% tendon zones stay bone-fixed; 15% aponeurotic cover; origin/insertion frames blend along route", "gluteus_maximus"},
        {"rectus_femoris", MuscleCompartment::AnteriorThigh, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Extends the knee and flexes the hip", "hip and knee joints", "Bipennate belly shortens up to 52% peak profile; proximal 10% / distal 20% tendon zones stay bone-fixed; 20% aponeurotic cover; origin/insertion frames blend along route", "vastus_lateralis,vastus_medialis,vastus_intermedius,sartorius"},
        {"vastus_lateralis", MuscleCompartment::AnteriorThigh, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Extends the knee from the lateral femoral shaft", "hip and knee joints", "Multipennate belly shortens up to 56% peak profile; proximal 10% / distal 18% tendon zones stay bone-fixed; 25% aponeurotic cover; origin/insertion frames blend along route", "rectus_femoris,vastus_medialis,vastus_intermedius,sartorius"},
        {"vastus_medialis", MuscleCompartment::AnteriorThigh, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Extends the knee and stabilises the patella medially", "hip and knee joints", "Multipennate belly shortens up to 64% peak profile; proximal 10% / distal 18% tendon zones stay bone-fixed; 20% aponeurotic cover; origin/insertion frames blend along route", "rectus_femoris,vastus_lateralis,vastus_intermedius,sartorius"},
        {"vastus_intermedius", MuscleCompartment::AnteriorThigh, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Extends the knee deep to rectus femoris", "hip and knee joints", "Unipennate belly shortens up to 54% peak profile; proximal 10% / distal 16% tendon zones stay bone-fixed; 20% aponeurotic cover; origin/insertion frames blend along route", "rectus_femoris,vastus_lateralis,vastus_medialis,sartorius"},
        {"biceps_femoris", MuscleCompartment::PosteriorThigh, MuscleAttachmentType::Mixed, MuscleAttachmentType::Tendon, "Flexes the knee and laterally rotates the flexed leg", "hip and knee joints", "Fusiform belly shortens up to 48% peak profile; proximal 10% / distal 16% tendon zones stay bone-fixed; 15% aponeurotic cover; origin/insertion frames blend along route", "semitendinosus,semimembranosus,biceps_femoris_long_head,biceps_femoris_short_head"},
        {"semitendinosus", MuscleCompartment::PosteriorThigh, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Extends the hip and flexes the knee; medially rotates the leg", "hip and knee joints", "Fusiform belly shortens up to 44% peak profile; proximal 10% / distal 24% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "biceps_femoris,semimembranosus,biceps_femoris_long_head,biceps_femoris_short_head"},
        {"semimembranosus", MuscleCompartment::PosteriorThigh, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Extends the hip and flexes the knee; stabilises the medial knee", "hip and knee joints", "Convergent belly shortens up to 48% peak profile; proximal 10% / distal 18% tendon zones stay bone-fixed; 20% aponeurotic cover; origin/insertion frames blend along route", "biceps_femoris,semitendinosus,biceps_femoris_long_head,biceps_femoris_short_head"},
        {"adductor_longus", MuscleCompartment::MedialThigh, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Adducts and flexes the hip", "hip and knee joints", "Convergent belly shortens up to 48% peak profile; proximal 10% / distal 16% tendon zones stay bone-fixed; 15% aponeurotic cover; origin/insertion frames blend along route", "adductor_magnus,adductor_brevis,gracilis,pectineus"},
        {"adductor_magnus", MuscleCompartment::MedialThigh, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Adducts the hip and extends the thigh posteriorly", "hip and knee joints", "Convergent belly shortens up to 50% peak profile; proximal 10% / distal 14% tendon zones stay bone-fixed; 25% aponeurotic cover; origin/insertion frames blend along route", "adductor_longus,adductor_brevis,gracilis,pectineus"},
        {"adductor_brevis", MuscleCompartment::MedialThigh, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Adducts the hip from the deep medial thigh", "hip and knee joints", "Convergent belly shortens up to 48% peak profile; proximal 12% / distal 16% tendon zones stay bone-fixed; 10% aponeurotic cover; origin/insertion frames blend along route", "adductor_longus,adductor_magnus,gracilis,pectineus"},
        {"sartorius", MuscleCompartment::AnteriorThigh, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Flexes, abducts and laterally rotates the hip; flexes the knee", "hip and knee joints", "ParallelStrap belly shortens up to 42% peak profile; proximal 8% / distal 16% tendon zones stay bone-fixed; 10% aponeurotic cover; origin/insertion frames blend along route", "rectus_femoris,vastus_lateralis,vastus_medialis,vastus_intermedius"},
        {"gracilis", MuscleCompartment::MedialThigh, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Adducts the hip and flexes the knee", "hip and knee joints", "ParallelStrap belly shortens up to 42% peak profile; proximal 10% / distal 18% tendon zones stay bone-fixed; 10% aponeurotic cover; origin/insertion frames blend along route", "adductor_longus,adductor_magnus,adductor_brevis,pectineus"},
        {"tibialis_anterior", MuscleCompartment::AnteriorLeg, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Dorsiflexes the ankle and inverts the foot", "knee, ankle and subtalar joints", "Fusiform belly shortens up to 50% peak profile; proximal 10% / distal 32% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "extensor_digitorum_longus,extensor_hallucis_longus"},
        {"tibialis_posterior", MuscleCompartment::DeepPosteriorLeg, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Plantarflexes and inverts the foot; supports the medial arch", "knee, ankle, subtalar and tarsometatarsal joints", "Unipennate belly shortens up to 48% peak profile; proximal 12% / distal 32% tendon zones stay bone-fixed; 15% aponeurotic cover; origin/insertion frames blend along route", "flexor_digitorum_longus,flexor_hallucis_longus"},
        {"gastrocnemius_medialis", MuscleCompartment::SuperficialPosteriorLeg, MuscleAttachmentType::Tendon, MuscleAttachmentType::Tendon, "Plantarflexes the ankle and flexes the knee from the medial head", "knee, ankle and subtalar joints", "Bipennate belly shortens up to 54% peak profile; proximal 10% / distal 28% tendon zones stay bone-fixed; 25% aponeurotic cover; origin/insertion frames blend along route", "gastrocnemius_lateralis,soleus,plantaris"},
        {"gastrocnemius_lateralis", MuscleCompartment::SuperficialPosteriorLeg, MuscleAttachmentType::Tendon, MuscleAttachmentType::Tendon, "Plantarflexes the ankle and flexes the knee from the lateral head", "knee, ankle and subtalar joints", "Bipennate belly shortens up to 52% peak profile; proximal 10% / distal 28% tendon zones stay bone-fixed; 25% aponeurotic cover; origin/insertion frames blend along route", "gastrocnemius_medialis,soleus,plantaris"},
        {"soleus", MuscleCompartment::SuperficialPosteriorLeg, MuscleAttachmentType::Tendon, MuscleAttachmentType::Tendon, "Plantarflexes the ankle in standing and walking", "knee, ankle and subtalar joints", "Multipennate belly shortens up to 50% peak profile; proximal 10% / distal 30% tendon zones stay bone-fixed; 35% aponeurotic cover; origin/insertion frames blend along route", "gastrocnemius_medialis,gastrocnemius_lateralis,plantaris"},
        {"peroneus_longus", MuscleCompartment::LateralLeg, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Plantarflexes and everts the foot; supports the transverse arch", "proximal/distal tibiofibular, ankle and subtalar joints", "ParallelStrap belly shortens up to 40% peak profile; proximal 10% / distal 40% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "peroneus_brevis"},
        {"peroneus_brevis", MuscleCompartment::LateralLeg, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Everts and weakly plantarflexes the foot", "proximal/distal tibiofibular, ankle and subtalar joints", "ParallelStrap belly shortens up to 44% peak profile; proximal 10% / distal 34% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "peroneus_longus"},
        {"biceps_long_head", MuscleCompartment::AnteriorArm, MuscleAttachmentType::Tendon, MuscleAttachmentType::DirectMuscular, "Flexes the elbow and supinates the forearm; stabilises the humeral head", "glenohumeral, humeroulnar and proximal radioulnar joints", "Fusiform belly shortens up to 54% peak profile; proximal 12% / distal 10% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "biceps_brachii,brachialis,biceps_short_head,coracobrachialis"},
        {"biceps_short_head", MuscleCompartment::AnteriorArm, MuscleAttachmentType::Tendon, MuscleAttachmentType::DirectMuscular, "Flexes the elbow and supinates the forearm from the coracoid", "glenohumeral, humeroulnar and proximal radioulnar joints", "Fusiform belly shortens up to 52% peak profile; proximal 10% / distal 10% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "biceps_brachii,brachialis,biceps_long_head,coracobrachialis"},
        {"coracobrachialis", MuscleCompartment::AnteriorArm, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Flexes and adducts the humerus", "glenohumeral, humeroulnar and proximal radioulnar joints", "Fusiform belly shortens up to 50% peak profile; proximal 10% / distal 12% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "biceps_brachii,brachialis,biceps_long_head,biceps_short_head"},
        {"teres_major", MuscleCompartment::Shoulder, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Medially rotates, adducts and extends the humerus", "glenohumeral and scapulothoracic articulations", "Convergent belly shortens up to 48% peak profile; proximal 10% / distal 10% tendon zones stay bone-fixed; 15% aponeurotic cover; origin/insertion frames blend along route", "deltoid_anterior,deltoid_lateral,deltoid_posterior"},
        {"teres_minor", MuscleCompartment::RotatorCuff, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Laterally rotates and weakly adducts the humerus", "glenohumeral joint", "Convergent belly shortens up to 50% peak profile; proximal 10% / distal 16% tendon zones stay bone-fixed; 10% aponeurotic cover; origin/insertion frames blend along route", "infraspinatus,supraspinatus,subscapularis"},
        {"infraspinatus", MuscleCompartment::RotatorCuff, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Laterally rotates the humerus and stabilises the glenohumeral joint", "glenohumeral joint", "Convergent belly shortens up to 48% peak profile; proximal 10% / distal 14% tendon zones stay bone-fixed; 25% aponeurotic cover; origin/insertion frames blend along route", "teres_minor,supraspinatus,subscapularis"},
        {"supraspinatus", MuscleCompartment::RotatorCuff, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Initiates shoulder abduction and compresses the humeral head", "glenohumeral joint", "Convergent belly shortens up to 46% peak profile; proximal 10% / distal 16% tendon zones stay bone-fixed; 20% aponeurotic cover; origin/insertion frames blend along route", "teres_minor,infraspinatus,subscapularis"},
        {"subscapularis", MuscleCompartment::RotatorCuff, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Medially rotates the humerus and stabilises the anterior shoulder", "glenohumeral joint", "Multipennate belly shortens up to 48% peak profile; proximal 10% / distal 12% tendon zones stay bone-fixed; 30% aponeurotic cover; origin/insertion frames blend along route", "teres_minor,infraspinatus,supraspinatus"},
        {"rhomboid_major", MuscleCompartment::IntermediateBack, MuscleAttachmentType::Aponeurosis, MuscleAttachmentType::DirectMuscular, "Retracts and downwardly rotates the scapula", "scapulothoracic and costovertebral joints", "ParallelStrap belly shortens up to 50% peak profile; proximal 10% / distal 12% tendon zones stay bone-fixed; 10% aponeurotic cover; origin/insertion frames blend along route", "rhomboids,rhomboid_minor,serratus_posterior_superior,serratus_posterior_inferior"},
        {"rhomboid_minor", MuscleCompartment::IntermediateBack, MuscleAttachmentType::Aponeurosis, MuscleAttachmentType::DirectMuscular, "Elevates and retracts the superior scapula", "scapulothoracic and costovertebral joints", "ParallelStrap belly shortens up to 48% peak profile; proximal 10% / distal 12% tendon zones stay bone-fixed; 10% aponeurotic cover; origin/insertion frames blend along route", "rhomboids,rhomboid_major,serratus_posterior_superior,serratus_posterior_inferior"},
        {"multifidus", MuscleCompartment::DeepBack, MuscleAttachmentType::Aponeurosis, MuscleAttachmentType::DirectMuscular, "Segmental extension and rotational stability of the vertebrae", "intervertebral, costovertebral and sacroiliac joints", "ParallelStrap belly shortens up to 50% peak profile; proximal 12% / distal 12% tendon zones stay bone-fixed; 10% aponeurotic cover; origin/insertion frames blend along route", "erector_spinae,iliocostalis,longissimus,spinalis"},
        {"quadratus_lumborum", MuscleCompartment::PosteriorAbdominal, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Fixes the twelfth rib and laterally flexes the lumbar spine", "lumbar spine, sacroiliac and hip joints", "ParallelStrap belly shortens up to 50% peak profile; proximal 10% / distal 10% tendon zones stay bone-fixed; 15% aponeurotic cover; origin/insertion frames blend along route", "psoas_major,iliacus"},
        {"pectoralis_major_clavicular", MuscleCompartment::Pectoral, MuscleAttachmentType::Mixed, MuscleAttachmentType::Tendon, "Flexes and adducts the humerus from the clavicular head", "glenohumeral and sternoclavicular joints", "Convergent belly shortens up to 52% peak profile; proximal 8% / distal 8% tendon zones stay bone-fixed; 35% aponeurotic cover; origin/insertion frames blend along route", "pectoralis_major,pectoralis_minor,pectoralis_major_sternocostal,pectoralis_major_abdominal"},
        {"pectoralis_major_sternocostal", MuscleCompartment::Pectoral, MuscleAttachmentType::Mixed, MuscleAttachmentType::Tendon, "Adducts and medially rotates the humerus from the sternocostal head", "glenohumeral and sternoclavicular joints", "Convergent belly shortens up to 60% peak profile; proximal 8% / distal 8% tendon zones stay bone-fixed; 45% aponeurotic cover; origin/insertion frames blend along route", "pectoralis_major,pectoralis_minor,pectoralis_major_clavicular,pectoralis_major_abdominal"},
        {"pectoralis_major_abdominal", MuscleCompartment::Pectoral, MuscleAttachmentType::Mixed, MuscleAttachmentType::Tendon, "Draws the humerus inferomedially from the costal margin", "glenohumeral and sternoclavicular joints", "Convergent belly shortens up to 66% peak profile; proximal 10% / distal 8% tendon zones stay bone-fixed; 30% aponeurotic cover; origin/insertion frames blend along route", "pectoralis_major,pectoralis_minor,pectoralis_major_clavicular,pectoralis_major_sternocostal"},
        {"pronator_teres", MuscleCompartment::AnteriorForearmSuperficial, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Pronates the forearm and assists elbow flexion", "elbow, proximal/distal radioulnar and wrist joints", "Fusiform belly shortens up to 44% peak profile; proximal 12% / distal 18% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "forearm_flexor_carpi_radialis,forearm_flexor_carpi_ulnaris,forearm_flexor_digitorum_superficialis,palmaris_longus"},
        {"palmaris_longus", MuscleCompartment::AnteriorForearmSuperficial, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Tenses the palmar aponeurosis and assists wrist flexion", "elbow, proximal/distal radioulnar and wrist joints", "ParallelStrap belly shortens up to 40% peak profile; proximal 14% / distal 42% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "forearm_flexor_carpi_radialis,forearm_flexor_carpi_ulnaris,forearm_flexor_digitorum_superficialis,pronator_teres"},
        {"forearm_flexor_digitorum_profundus", MuscleCompartment::AnteriorForearmDeep, MuscleAttachmentType::Tendon, MuscleAttachmentType::DirectMuscular, "Flexes the distal interphalangeal joints and wrist", "elbow, radioulnar and wrist joints", "ParallelStrap belly shortens up to 46% peak profile; proximal 14% / distal 34% tendon zones stay bone-fixed; 15% aponeurotic cover; origin/insertion frames blend along route", "forearm_flexor_pollicis_longus,pronator_quadratus"},
        {"forearm_flexor_pollicis_longus", MuscleCompartment::AnteriorForearmDeep, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Flexes the thumb interphalangeal joint and wrist", "elbow, radioulnar and wrist joints", "Fusiform belly shortens up to 42% peak profile; proximal 14% / distal 36% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "forearm_flexor_digitorum_profundus,pronator_quadratus"},
        {"forearm_extensor_carpi_radialis_longus", MuscleCompartment::PosteriorForearmSuperficial, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Extends and abducts the wrist", "elbow, radioulnar and wrist joints", "Fusiform belly shortens up to 48% peak profile; proximal 14% / distal 30% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "forearm_extensor_digitorum,forearm_extensor_carpi_ulnaris,forearm_extensor_carpi_radialis_brevis,forearm_extensor_digiti_minimi"},
        {"forearm_extensor_carpi_radialis_brevis", MuscleCompartment::PosteriorForearmSuperficial, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Extends and abducts the wrist from the proximal forearm", "elbow, radioulnar and wrist joints", "Fusiform belly shortens up to 52% peak profile; proximal 14% / distal 30% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "forearm_extensor_digitorum,forearm_extensor_carpi_ulnaris,forearm_extensor_carpi_radialis_longus,forearm_extensor_digiti_minimi"},
        {"forearm_extensor_digiti_minimi", MuscleCompartment::PosteriorForearmSuperficial, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Extends the little finger and assists wrist extension", "elbow, radioulnar and wrist joints", "ParallelStrap belly shortens up to 42% peak profile; proximal 14% / distal 34% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "forearm_extensor_digitorum,forearm_extensor_carpi_ulnaris,forearm_extensor_carpi_radialis_longus,forearm_extensor_carpi_radialis_brevis"},
        {"forearm_extensor_pollicis_longus", MuscleCompartment::PosteriorForearmDeep, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Extends and abducts the thumb", "elbow, radioulnar, wrist and carpometacarpal joints", "Unipennate belly shortens up to 40% peak profile; proximal 14% / distal 36% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "forearm_extensor_carpi_radialis,forearm_extensor_pollicis_brevis,supinator,extensor_indicis"},
        {"forearm_extensor_pollicis_brevis", MuscleCompartment::PosteriorForearmDeep, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Extends the thumb metacarpophalangeal joint", "elbow, radioulnar, wrist and carpometacarpal joints", "Unipennate belly shortens up to 44% peak profile; proximal 14% / distal 34% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "forearm_extensor_carpi_radialis,forearm_extensor_pollicis_longus,supinator,extensor_indicis"},
        {"supinator", MuscleCompartment::PosteriorForearmDeep, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Supinates the forearm", "elbow, radioulnar, wrist and carpometacarpal joints", "Convergent belly shortens up to 45% peak profile; proximal 12% / distal 14% tendon zones stay bone-fixed; 15% aponeurotic cover; origin/insertion frames blend along route", "forearm_extensor_carpi_radialis,forearm_extensor_pollicis_longus,forearm_extensor_pollicis_brevis,extensor_indicis"},
        {"pronator_quadratus", MuscleCompartment::AnteriorForearmDeep, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Pronates the forearm distally", "elbow, radioulnar and wrist joints", "ParallelStrap belly shortens up to 50% peak profile; proximal 14% / distal 16% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "forearm_flexor_digitorum_profundus,forearm_flexor_pollicis_longus"},
        {"iliopsoas", MuscleCompartment::AnteriorThigh, MuscleAttachmentType::Tendon, MuscleAttachmentType::Tendon, "Flexes the hip as the common distal iliopsoas tendon", "hip and knee joints", "Fusiform belly shortens up to 52% peak profile; proximal 12% / distal 8% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "rectus_femoris,vastus_lateralis,vastus_medialis,vastus_intermedius"},
        {"pectineus", MuscleCompartment::MedialThigh, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Flexes and adducts the hip", "hip and knee joints", "Convergent belly shortens up to 48% peak profile; proximal 12% / distal 12% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "adductor_longus,adductor_magnus,adductor_brevis,gracilis"},
        {"extensor_digitorum_longus", MuscleCompartment::AnteriorLeg, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Extends the lateral four toes and dorsiflexes the ankle", "knee, ankle and subtalar joints", "Unipennate belly shortens up to 46% peak profile; proximal 10% / distal 34% tendon zones stay bone-fixed; 10% aponeurotic cover; origin/insertion frames blend along route", "tibialis_anterior,extensor_hallucis_longus"},
        {"extensor_hallucis_longus", MuscleCompartment::AnteriorLeg, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Extends the hallux and dorsiflexes the ankle", "knee, ankle and subtalar joints", "Fusiform belly shortens up to 44% peak profile; proximal 10% / distal 36% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "tibialis_anterior,extensor_digitorum_longus"},
        {"flexor_digitorum_longus", MuscleCompartment::DeepPosteriorLeg, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Flexes the lateral four toes and plantarflexes the ankle", "knee, ankle, subtalar and tarsometatarsal joints", "Unipennate belly shortens up to 46% peak profile; proximal 12% / distal 36% tendon zones stay bone-fixed; 10% aponeurotic cover; origin/insertion frames blend along route", "tibialis_posterior,flexor_hallucis_longus"},
        {"flexor_hallucis_longus", MuscleCompartment::DeepPosteriorLeg, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Flexes the hallux and supports the medial longitudinal arch", "knee, ankle, subtalar and tarsometatarsal joints", "Unipennate belly shortens up to 48% peak profile; proximal 12% / distal 38% tendon zones stay bone-fixed; 10% aponeurotic cover; origin/insertion frames blend along route", "tibialis_posterior,flexor_digitorum_longus"},
        {"frontalis", MuscleCompartment::Scalp, MuscleAttachmentType::Aponeurosis, MuscleAttachmentType::DirectMuscular, "Elevates the eyebrows and wrinkles the forehead", "cranial vault (loose areolar plane)", "ParallelStrap belly shortens up to 50% peak profile; proximal 8% / distal 10% tendon zones stay bone-fixed; 35% aponeurotic cover; origin/insertion frames blend along route", "occipitalis"},
        {"temporalis", MuscleCompartment::Mastication, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Elevates and retracts the mandible", "temporomandibular joint", "Convergent belly shortens up to 46% peak profile; proximal 8% / distal 10% tendon zones stay bone-fixed; 30% aponeurotic cover; origin/insertion frames blend along route", "masseter,pterygoideus_medialis,pterygoideus_lateralis"},
        {"orbicularis_oculi", MuscleCompartment::FacialExpression, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Closes the eyelids", "facial skeleton and modiolus / orbital margin", "Circular belly shortens up to 50% peak profile; proximal 6% / distal 6% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "zygomaticus_major,zygomaticus_minor,risorius,buccinator"},
        {"zygomaticus_major", MuscleCompartment::FacialExpression, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Elevates the oral commissure in smiling", "facial skeleton and modiolus / orbital margin", "ParallelStrap belly shortens up to 48% peak profile; proximal 8% / distal 10% tendon zones stay bone-fixed; 10% aponeurotic cover; origin/insertion frames blend along route", "orbicularis_oculi,zygomaticus_minor,risorius,buccinator"},
        {"zygomaticus_minor", MuscleCompartment::FacialExpression, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Elevates the upper lip", "facial skeleton and modiolus / orbital margin", "ParallelStrap belly shortens up to 48% peak profile; proximal 8% / distal 10% tendon zones stay bone-fixed; 10% aponeurotic cover; origin/insertion frames blend along route", "orbicularis_oculi,zygomaticus_major,risorius,buccinator"},
        {"risorius", MuscleCompartment::FacialExpression, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Retracts the oral commissure", "facial skeleton and modiolus / orbital margin", "ParallelStrap belly shortens up to 48% peak profile; proximal 8% / distal 10% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "orbicularis_oculi,zygomaticus_major,zygomaticus_minor,buccinator"},
        {"buccinator", MuscleCompartment::FacialExpression, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Compresses the cheek against the teeth", "facial skeleton and modiolus / orbital margin", "Convergent belly shortens up to 48% peak profile; proximal 10% / distal 12% tendon zones stay bone-fixed; 30% aponeurotic cover; origin/insertion frames blend along route", "orbicularis_oculi,zygomaticus_major,zygomaticus_minor,risorius"},
        {"masseter", MuscleCompartment::Mastication, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Elevates the mandible during chewing", "temporomandibular joint", "Multipennate belly shortens up to 52% peak profile; proximal 8% / distal 10% tendon zones stay bone-fixed; 20% aponeurotic cover; origin/insertion frames blend along route", "temporalis,pterygoideus_medialis,pterygoideus_lateralis"},
        {"orbicularis_oris", MuscleCompartment::FacialExpression, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Closes, protrudes and rounds the lips", "facial skeleton and modiolus / orbital margin", "Sphincter belly shortens up to 50% peak profile; proximal 6% / distal 6% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "orbicularis_oculi,zygomaticus_major,zygomaticus_minor,risorius"},
        {"mentalis", MuscleCompartment::FacialExpression, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Elevates and protrudes the lower lip", "facial skeleton and modiolus / orbital margin", "ParallelStrap belly shortens up to 50% peak profile; proximal 8% / distal 10% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "orbicularis_oculi,zygomaticus_major,zygomaticus_minor,risorius"},
        {"depressor_anguli_oris", MuscleCompartment::FacialExpression, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Depresses the oral commissure", "facial skeleton and modiolus / orbital margin", "ParallelStrap belly shortens up to 48% peak profile; proximal 8% / distal 10% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "orbicularis_oculi,zygomaticus_major,zygomaticus_minor,risorius"},
        {"nasalis", MuscleCompartment::FacialExpression, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Compresses and flares the nasal aperture", "facial skeleton and modiolus / orbital margin", "ParallelStrap belly shortens up to 48% peak profile; proximal 8% / distal 8% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "orbicularis_oculi,zygomaticus_major,zygomaticus_minor,risorius"},
        {"sternocleidomastoid", MuscleCompartment::LateralNeck, MuscleAttachmentType::Mixed, MuscleAttachmentType::Mixed, "Rotates and flexes the head; accessory inspiration", "cervical spine and first/second ribs", "ParallelStrap belly shortens up to 46% peak profile; proximal 10% / distal 10% tendon zones stay bone-fixed; 15% aponeurotic cover; origin/insertion frames blend along route", "scalenus_anterior,scalenus_medius,scalenus_posterior"},
        {"platysma", MuscleCompartment::FacialExpression, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Tenses the neck skin and depresses the lower lip", "facial skeleton and modiolus / orbital margin", "ParallelStrap belly shortens up to 44% peak profile; proximal 8% / distal 10% tendon zones stay bone-fixed; 35% aponeurotic cover; origin/insertion frames blend along route", "orbicularis_oculi,zygomaticus_major,zygomaticus_minor,risorius"},
        {"corrugator_supercilii", MuscleCompartment::FacialExpression, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Furrows the brow and draws it medially", "facial skeleton and modiolus / orbital margin", "ParallelStrap belly shortens up to 50% peak profile; proximal 6% / distal 8% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "orbicularis_oculi,zygomaticus_major,zygomaticus_minor,risorius"},
        {"levator_labii_superioris", MuscleCompartment::FacialExpression, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Elevates the upper lip", "facial skeleton and modiolus / orbital margin", "ParallelStrap belly shortens up to 50% peak profile; proximal 8% / distal 10% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "orbicularis_oculi,zygomaticus_major,zygomaticus_minor,risorius"},
        {"levator_labii_superioris_alaeque_nasi", MuscleCompartment::FacialExpression, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Elevates the upper lip and dilates the nostril", "facial skeleton and modiolus / orbital margin", "ParallelStrap belly shortens up to 48% peak profile; proximal 8% / distal 10% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "orbicularis_oculi,zygomaticus_major,zygomaticus_minor,risorius"},
        {"levator_anguli_oris", MuscleCompartment::FacialExpression, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Elevates the oral commissure", "facial skeleton and modiolus / orbital margin", "ParallelStrap belly shortens up to 48% peak profile; proximal 8% / distal 10% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "orbicularis_oculi,zygomaticus_major,zygomaticus_minor,risorius"},
        {"depressor_labii_inferioris", MuscleCompartment::FacialExpression, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Depresses and everts the lower lip", "facial skeleton and modiolus / orbital margin", "ParallelStrap belly shortens up to 48% peak profile; proximal 8% / distal 10% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "orbicularis_oculi,zygomaticus_major,zygomaticus_minor,risorius"},
        {"occipitalis", MuscleCompartment::Scalp, MuscleAttachmentType::Aponeurosis, MuscleAttachmentType::DirectMuscular, "Retracts the galea aponeurotica and moves the scalp", "cranial vault (loose areolar plane)", "ParallelStrap belly shortens up to 50% peak profile; proximal 8% / distal 10% tendon zones stay bone-fixed; 25% aponeurotic cover; origin/insertion frames blend along route", "frontalis"},
        {"pterygoideus_medialis", MuscleCompartment::Mastication, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Elevates the mandible and assists grinding", "temporomandibular joint", "Unipennate belly shortens up to 50% peak profile; proximal 8% / distal 10% tendon zones stay bone-fixed; 10% aponeurotic cover; origin/insertion frames blend along route", "temporalis,masseter,pterygoideus_lateralis"},
        {"pterygoideus_lateralis", MuscleCompartment::Mastication, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Protrudes and opens the mandible", "temporomandibular joint", "Unipennate belly shortens up to 48% peak profile; proximal 8% / distal 10% tendon zones stay bone-fixed; 5% aponeurotic cover; origin/insertion frames blend along route", "temporalis,masseter,pterygoideus_medialis"},
        {"scalenus_anterior", MuscleCompartment::LateralNeck, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Elevates the first rib and flexes the neck", "cervical spine and first/second ribs", "ParallelStrap belly shortens up to 46% peak profile; proximal 8% / distal 14% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "sternocleidomastoid,scalenus_medius,scalenus_posterior"},
        {"scalenus_medius", MuscleCompartment::LateralNeck, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Elevates the first rib and laterally flexes the neck", "cervical spine and first/second ribs", "ParallelStrap belly shortens up to 47% peak profile; proximal 8% / distal 14% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "sternocleidomastoid,scalenus_anterior,scalenus_posterior"},
        {"scalenus_posterior", MuscleCompartment::LateralNeck, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Elevates the second rib and laterally flexes the neck", "cervical spine and first/second ribs", "ParallelStrap belly shortens up to 48% peak profile; proximal 8% / distal 14% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "sternocleidomastoid,scalenus_anterior,scalenus_medius"},
        {"longus_capitis", MuscleCompartment::AnteriorNeck, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Flexes the head and upper cervical spine", "cervical spine and atlanto-occipital joint", "ParallelStrap belly shortens up to 50% peak profile; proximal 10% / distal 12% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "longus_colli"},
        {"longus_colli", MuscleCompartment::AnteriorNeck, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Flexes and stabilises the cervical spine", "cervical spine and atlanto-occipital joint", "ParallelStrap belly shortens up to 50% peak profile; proximal 10% / distal 12% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "longus_capitis"},
        {"splenius_capitis", MuscleCompartment::PosteriorNeck, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Extends and rotates the head", "cervicothoracic spine and occiput", "Convergent belly shortens up to 52% peak profile; proximal 8% / distal 10% tendon zones stay bone-fixed; 10% aponeurotic cover; origin/insertion frames blend along route", "splenius_cervicis,levator_scapulae"},
        {"splenius_cervicis", MuscleCompartment::PosteriorNeck, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Extends and rotates the cervical spine", "cervicothoracic spine and occiput", "Convergent belly shortens up to 52% peak profile; proximal 8% / distal 10% tendon zones stay bone-fixed; 8% aponeurotic cover; origin/insertion frames blend along route", "splenius_capitis,levator_scapulae"},
        {"levator_scapulae", MuscleCompartment::PosteriorNeck, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Elevates and downwardly rotates the scapula", "cervicothoracic spine and occiput", "Convergent belly shortens up to 50% peak profile; proximal 8% / distal 12% tendon zones stay bone-fixed; 10% aponeurotic cover; origin/insertion frames blend along route", "splenius_capitis,splenius_cervicis"},
        {"digastricus", MuscleCompartment::Suprahyoid, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Elevates the hyoid and assists jaw opening", "mandible, hyoid and temporal bone", "ParallelStrap belly shortens up to 46% peak profile; proximal 18% / distal 22% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "mylohyoideus,geniohyoideus,stylohyoideus"},
        {"mylohyoideus", MuscleCompartment::Suprahyoid, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Elevates the floor of the mouth and hyoid", "mandible, hyoid and temporal bone", "Convergent belly shortens up to 50% peak profile; proximal 8% / distal 10% tendon zones stay bone-fixed; 30% aponeurotic cover; origin/insertion frames blend along route", "digastricus,geniohyoideus,stylohyoideus"},
        {"geniohyoideus", MuscleCompartment::Suprahyoid, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Elevates and protracts the hyoid", "mandible, hyoid and temporal bone", "ParallelStrap belly shortens up to 50% peak profile; proximal 8% / distal 12% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "digastricus,mylohyoideus,stylohyoideus"},
        {"stylohyoideus", MuscleCompartment::Suprahyoid, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Elevates and retracts the hyoid", "mandible, hyoid and temporal bone", "ParallelStrap belly shortens up to 48% peak profile; proximal 12% / distal 18% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "digastricus,mylohyoideus,geniohyoideus"},
        {"sternohyoideus", MuscleCompartment::Infrahyoid, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Depresses the hyoid after swallowing", "hyoid, thyroid/cricoid cartilage and sternum", "ParallelStrap belly shortens up to 48% peak profile; proximal 8% / distal 12% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "omohyoideus,sternothyroideus,thyrohyoideus"},
        {"omohyoideus", MuscleCompartment::Infrahyoid, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Depresses and steadies the hyoid", "hyoid, thyroid/cricoid cartilage and sternum", "ParallelStrap belly shortens up to 46% peak profile; proximal 10% / distal 16% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "sternohyoideus,sternothyroideus,thyrohyoideus"},
        {"sternothyroideus", MuscleCompartment::Infrahyoid, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Depresses the larynx and hyoid", "hyoid, thyroid/cricoid cartilage and sternum", "ParallelStrap belly shortens up to 48% peak profile; proximal 8% / distal 12% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "sternohyoideus,omohyoideus,thyrohyoideus"},
        {"thyrohyoideus", MuscleCompartment::Infrahyoid, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Elevates the larynx or depresses the hyoid", "hyoid, thyroid/cricoid cartilage and sternum", "ParallelStrap belly shortens up to 50% peak profile; proximal 8% / distal 12% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "sternohyoideus,omohyoideus,sternothyroideus"},
        {"subclavius", MuscleCompartment::ThoracicWall, MuscleAttachmentType::Aponeurosis, MuscleAttachmentType::Tendon, "Depresses and stabilises the clavicle", "costovertebral and sternocostal joints", "ParallelStrap belly shortens up to 50% peak profile; proximal 10% / distal 14% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "serratus_anterior,intercostales_externi,intercostales_interni,transversus_thoracis"},
        {"transversus_thoracis", MuscleCompartment::ThoracicWall, MuscleAttachmentType::Aponeurosis, MuscleAttachmentType::Tendon, "Depresses the costal cartilages during expiration", "costovertebral and sternocostal joints", "Convergent belly shortens up to 48% peak profile; proximal 8% / distal 10% tendon zones stay bone-fixed; 35% aponeurotic cover; origin/insertion frames blend along route", "serratus_anterior,intercostales_externi,intercostales_interni,subclavius"},
        {"iliocostalis", MuscleCompartment::DeepBack, MuscleAttachmentType::Aponeurosis, MuscleAttachmentType::DirectMuscular, "Extends and laterally flexes the spine from the iliac crest to the ribs", "intervertebral, costovertebral and sacroiliac joints", "ParallelStrap belly shortens up to 50% peak profile; proximal 8% / distal 12% tendon zones stay bone-fixed; 10% aponeurotic cover; origin/insertion frames blend along route", "erector_spinae,multifidus,longissimus,spinalis"},
        {"longissimus", MuscleCompartment::DeepBack, MuscleAttachmentType::Aponeurosis, MuscleAttachmentType::DirectMuscular, "Extends and laterally flexes the spine as the intermediate erector column", "intervertebral, costovertebral and sacroiliac joints", "ParallelStrap belly shortens up to 50% peak profile; proximal 8% / distal 10% tendon zones stay bone-fixed; 10% aponeurotic cover; origin/insertion frames blend along route", "erector_spinae,multifidus,iliocostalis,spinalis"},
        {"spinalis", MuscleCompartment::DeepBack, MuscleAttachmentType::Aponeurosis, MuscleAttachmentType::DirectMuscular, "Extends the thoracic spine close to the spinous processes", "intervertebral, costovertebral and sacroiliac joints", "ParallelStrap belly shortens up to 50% peak profile; proximal 8% / distal 10% tendon zones stay bone-fixed; 8% aponeurotic cover; origin/insertion frames blend along route", "erector_spinae,multifidus,iliocostalis,longissimus"},
        {"rotatores", MuscleCompartment::DeepBack, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Fine segmental vertebral rotation and proprioceptive stabilisation", "intervertebral, costovertebral and sacroiliac joints", "ParallelStrap belly shortens up to 45% peak profile; proximal 8% / distal 10% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "erector_spinae,multifidus,iliocostalis,longissimus"},
        {"serratus_posterior_superior", MuscleCompartment::IntermediateBack, MuscleAttachmentType::Aponeurosis, MuscleAttachmentType::Tendon, "Elevates the upper ribs during inspiration", "scapulothoracic and costovertebral joints", "Convergent belly shortens up to 48% peak profile; proximal 8% / distal 10% tendon zones stay bone-fixed; 22% aponeurotic cover; origin/insertion frames blend along route", "rhomboids,rhomboid_major,rhomboid_minor,serratus_posterior_inferior"},
        {"serratus_posterior_inferior", MuscleCompartment::IntermediateBack, MuscleAttachmentType::Aponeurosis, MuscleAttachmentType::Tendon, "Depresses the lower ribs during expiration", "scapulothoracic and costovertebral joints", "Convergent belly shortens up to 48% peak profile; proximal 8% / distal 10% tendon zones stay bone-fixed; 22% aponeurotic cover; origin/insertion frames blend along route", "rhomboids,rhomboid_major,rhomboid_minor,serratus_posterior_superior"},
        {"extensor_indicis", MuscleCompartment::PosteriorForearmDeep, MuscleAttachmentType::Tendon, MuscleAttachmentType::DirectMuscular, "Extends the index finger independently", "elbow, radioulnar, wrist and carpometacarpal joints", "ParallelStrap belly shortens up to 42% peak profile; proximal 14% / distal 34% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "forearm_extensor_carpi_radialis,forearm_extensor_pollicis_longus,forearm_extensor_pollicis_brevis,supinator"},
        {"abductor_pollicis_longus", MuscleCompartment::PosteriorForearmDeep, MuscleAttachmentType::Tendon, MuscleAttachmentType::DirectMuscular, "Abducts and extends the thumb at the carpometacarpal joint", "elbow, radioulnar, wrist and carpometacarpal joints", "Unipennate belly shortens up to 42% peak profile; proximal 14% / distal 34% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "forearm_extensor_carpi_radialis,forearm_extensor_pollicis_longus,forearm_extensor_pollicis_brevis,supinator"},
        {"abductor_pollicis_brevis", MuscleCompartment::Thenar, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Abducts the thumb at the carpometacarpal joint", "carpometacarpal and metacarpophalangeal joints of the thumb", "Fusiform belly shortens up to 52% peak profile; proximal 10% / distal 12% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "flexor_pollicis_brevis,opponens_pollicis,adductor_pollicis"},
        {"flexor_pollicis_brevis", MuscleCompartment::Thenar, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Flexes the thumb metacarpophalangeal joint", "carpometacarpal and metacarpophalangeal joints of the thumb", "Fusiform belly shortens up to 52% peak profile; proximal 12% / distal 16% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "abductor_pollicis_brevis,opponens_pollicis,adductor_pollicis"},
        {"opponens_pollicis", MuscleCompartment::Thenar, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Opposes the thumb across the palm", "carpometacarpal and metacarpophalangeal joints of the thumb", "ParallelStrap belly shortens up to 50% peak profile; proximal 10% / distal 14% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "abductor_pollicis_brevis,flexor_pollicis_brevis,adductor_pollicis"},
        {"adductor_pollicis", MuscleCompartment::Thenar, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Adducts the thumb toward the index finger", "carpometacarpal and metacarpophalangeal joints of the thumb", "Convergent belly shortens up to 50% peak profile; proximal 10% / distal 14% tendon zones stay bone-fixed; 15% aponeurotic cover; origin/insertion frames blend along route", "abductor_pollicis_brevis,flexor_pollicis_brevis,opponens_pollicis"},
        {"abductor_digiti_minimi", MuscleCompartment::Hypothenar, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Abducts the little finger", "carpometacarpal and metacarpophalangeal joints of the fifth digit", "Fusiform belly shortens up to 52% peak profile; proximal 10% / distal 14% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "flexor_digiti_minimi_brevis,opponens_digiti_minimi"},
        {"flexor_digiti_minimi_brevis", MuscleCompartment::Hypothenar, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Flexes the little finger at the metacarpophalangeal joint", "carpometacarpal and metacarpophalangeal joints of the fifth digit", "Fusiform belly shortens up to 52% peak profile; proximal 12% / distal 16% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "abductor_digiti_minimi,opponens_digiti_minimi"},
        {"opponens_digiti_minimi", MuscleCompartment::Hypothenar, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Opposes the little finger toward the thumb", "carpometacarpal and metacarpophalangeal joints of the fifth digit", "ParallelStrap belly shortens up to 50% peak profile; proximal 10% / distal 14% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "abductor_digiti_minimi,flexor_digiti_minimi_brevis"},
        {"lumbrical_1", MuscleCompartment::IntrinsicHand, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Flexes the index MCP and extends the IP joints", "metacarpophalangeal and interphalangeal joints", "Fusiform belly shortens up to 45% peak profile; proximal 10% / distal 20% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "lumbrical_2,lumbrical_3,lumbrical_4,dorsal_interossei_1"},
        {"lumbrical_2", MuscleCompartment::IntrinsicHand, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Flexes the middle MCP and extends the IP joints", "metacarpophalangeal and interphalangeal joints", "Fusiform belly shortens up to 45% peak profile; proximal 10% / distal 20% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "lumbrical_1,lumbrical_3,lumbrical_4,dorsal_interossei_1"},
        {"lumbrical_3", MuscleCompartment::IntrinsicHand, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Flexes the ring MCP and extends the IP joints", "metacarpophalangeal and interphalangeal joints", "Fusiform belly shortens up to 45% peak profile; proximal 10% / distal 20% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "lumbrical_1,lumbrical_2,lumbrical_4,dorsal_interossei_1"},
        {"lumbrical_4", MuscleCompartment::IntrinsicHand, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Flexes the little MCP and extends the IP joints", "metacarpophalangeal and interphalangeal joints", "Fusiform belly shortens up to 45% peak profile; proximal 10% / distal 20% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "lumbrical_1,lumbrical_2,lumbrical_3,dorsal_interossei_1"},
        {"dorsal_interossei_1", MuscleCompartment::IntrinsicHand, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Abducts and stabilises the index finger", "metacarpophalangeal and interphalangeal joints", "Bipennate belly shortens up to 50% peak profile; proximal 12% / distal 18% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "lumbrical_1,lumbrical_2,lumbrical_3,lumbrical_4"},
        {"dorsal_interossei_2", MuscleCompartment::IntrinsicHand, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Abducts the middle finger", "metacarpophalangeal and interphalangeal joints", "Bipennate belly shortens up to 50% peak profile; proximal 12% / distal 18% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "lumbrical_1,lumbrical_2,lumbrical_3,lumbrical_4"},
        {"dorsal_interossei_3", MuscleCompartment::IntrinsicHand, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Abducts the ring finger", "metacarpophalangeal and interphalangeal joints", "Bipennate belly shortens up to 50% peak profile; proximal 12% / distal 18% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "lumbrical_1,lumbrical_2,lumbrical_3,lumbrical_4"},
        {"dorsal_interossei_4", MuscleCompartment::IntrinsicHand, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Abducts the little finger", "metacarpophalangeal and interphalangeal joints", "Bipennate belly shortens up to 50% peak profile; proximal 12% / distal 18% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "lumbrical_1,lumbrical_2,lumbrical_3,lumbrical_4"},
        {"palmar_interossei_1", MuscleCompartment::IntrinsicHand, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Adducts the index finger toward the middle finger", "metacarpophalangeal and interphalangeal joints", "Unipennate belly shortens up to 48% peak profile; proximal 12% / distal 18% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "lumbrical_1,lumbrical_2,lumbrical_3,lumbrical_4"},
        {"palmar_interossei_2", MuscleCompartment::IntrinsicHand, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Adducts the ring finger toward the middle finger", "metacarpophalangeal and interphalangeal joints", "Unipennate belly shortens up to 48% peak profile; proximal 12% / distal 18% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "lumbrical_1,lumbrical_2,lumbrical_3,lumbrical_4"},
        {"palmar_interossei_3", MuscleCompartment::IntrinsicHand, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Adducts the little finger toward the ring finger", "metacarpophalangeal and interphalangeal joints", "Unipennate belly shortens up to 48% peak profile; proximal 12% / distal 18% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "lumbrical_1,lumbrical_2,lumbrical_3,lumbrical_4"},
        {"pyramidalis", MuscleCompartment::AnteriorAbdominal, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Tenses the linea alba and assists lower abdominal flexion", "thoracolumbar spine, pelvic ring and pubic symphysis", "ParallelStrap belly shortens up to 42% peak profile; proximal 8% / distal 12% tendon zones stay bone-fixed; 10% aponeurotic cover; origin/insertion frames blend along route", "rectus_abdominis"},
        {"psoas_major", MuscleCompartment::PosteriorAbdominal, MuscleAttachmentType::Tendon, MuscleAttachmentType::Tendon, "Flexes the hip and stabilises the lumbar spine", "lumbar spine, sacroiliac and hip joints", "Fusiform belly shortens up to 52% peak profile; proximal 8% / distal 14% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "quadratus_lumborum,iliacus"},
        {"iliacus", MuscleCompartment::PosteriorAbdominal, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Flexes the hip from the iliac fossa", "lumbar spine, sacroiliac and hip joints", "Convergent belly shortens up to 50% peak profile; proximal 8% / distal 12% tendon zones stay bone-fixed; 20% aponeurotic cover; origin/insertion frames blend along route", "quadratus_lumborum,psoas_major"},
        {"gemellus_superior", MuscleCompartment::DeepGluteal, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Laterally rotates the hip alongside obturator internus", "sacroiliac and hip joints", "ParallelStrap belly shortens up to 48% peak profile; proximal 10% / distal 14% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "gluteus_medius,gluteus_minimus,piriformis,obturator_internus"},
        {"gemellus_inferior", MuscleCompartment::DeepGluteal, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Laterally rotates the hip alongside obturator internus", "sacroiliac and hip joints", "ParallelStrap belly shortens up to 48% peak profile; proximal 10% / distal 14% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "gluteus_medius,gluteus_minimus,piriformis,obturator_internus"},
        {"biceps_femoris_long_head", MuscleCompartment::PosteriorThigh, MuscleAttachmentType::Tendon, MuscleAttachmentType::Tendon, "Extends the hip and flexes the knee from the ischial tuberosity", "hip and knee joints", "Fusiform belly shortens up to 48% peak profile; proximal 10% / distal 18% tendon zones stay bone-fixed; 8% aponeurotic cover; origin/insertion frames blend along route", "biceps_femoris,semitendinosus,semimembranosus,biceps_femoris_short_head"},
        {"biceps_femoris_short_head", MuscleCompartment::PosteriorThigh, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Flexes the knee from the distal femoral shaft", "hip and knee joints", "Fusiform belly shortens up to 52% peak profile; proximal 10% / distal 18% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "biceps_femoris,semitendinosus,semimembranosus,biceps_femoris_long_head"},
        {"popliteus", MuscleCompartment::Popliteal, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Unlocks the knee by laterally rotating the femur on the tibia", "knee and proximal tibiofibular joints", "Convergent belly shortens up to 48% peak profile; proximal 10% / distal 14% tendon zones stay bone-fixed; 25% aponeurotic cover; origin/insertion frames blend along route", "diaphragm"},
        {"articularis_genus", MuscleCompartment::AnteriorThigh, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Retracts the suprapatellar bursa during knee extension", "hip and knee joints", "ParallelStrap belly shortens up to 50% peak profile; proximal 10% / distal 14% tendon zones stay bone-fixed; 10% aponeurotic cover; origin/insertion frames blend along route", "rectus_femoris,vastus_lateralis,vastus_medialis,vastus_intermedius"},
        {"plantaris", MuscleCompartment::SuperficialPosteriorLeg, MuscleAttachmentType::Tendon, MuscleAttachmentType::Tendon, "Weakly assists plantarflexion and knee flexion", "knee, ankle and subtalar joints", "Fusiform belly shortens up to 40% peak profile; proximal 12% / distal 46% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "gastrocnemius_medialis,gastrocnemius_lateralis,soleus"},
        {"extensor_digitorum_brevis", MuscleCompartment::DorsalFoot, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Extends the lateral four toes", "subtalar, midtarsal and metatarsophalangeal joints", "ParallelStrap belly shortens up to 50% peak profile; proximal 8% / distal 16% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "extensor_hallucis_brevis"},
        {"extensor_hallucis_brevis", MuscleCompartment::DorsalFoot, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Extends the hallux", "subtalar, midtarsal and metatarsophalangeal joints", "ParallelStrap belly shortens up to 50% peak profile; proximal 8% / distal 16% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "extensor_digitorum_brevis"},
        {"abductor_hallucis", MuscleCompartment::PlantarFoot, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Abducts and flexes the hallux", "subtalar, midtarsal, metatarsophalangeal and interphalangeal joints", "Fusiform belly shortens up to 50% peak profile; proximal 10% / distal 16% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "flexor_digitorum_brevis,abductor_digiti_minimi_pedis,quadratus_plantae,lumbricals_pedis"},
        {"flexor_digitorum_brevis", MuscleCompartment::PlantarFoot, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Flexes the lateral four toes", "subtalar, midtarsal, metatarsophalangeal and interphalangeal joints", "Fusiform belly shortens up to 48% peak profile; proximal 10% / distal 16% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "abductor_hallucis,abductor_digiti_minimi_pedis,quadratus_plantae,lumbricals_pedis"},
        {"abductor_digiti_minimi_pedis", MuscleCompartment::PlantarFoot, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Abducts and flexes the fifth toe", "subtalar, midtarsal, metatarsophalangeal and interphalangeal joints", "Fusiform belly shortens up to 50% peak profile; proximal 10% / distal 16% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "abductor_hallucis,flexor_digitorum_brevis,quadratus_plantae,lumbricals_pedis"},
        {"quadratus_plantae", MuscleCompartment::PlantarFoot, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Straightens the oblique pull of flexor digitorum longus", "subtalar, midtarsal, metatarsophalangeal and interphalangeal joints", "Convergent belly shortens up to 48% peak profile; proximal 10% / distal 16% tendon zones stay bone-fixed; 15% aponeurotic cover; origin/insertion frames blend along route", "abductor_hallucis,flexor_digitorum_brevis,abductor_digiti_minimi_pedis,lumbricals_pedis"},
        {"lumbricals_pedis", MuscleCompartment::PlantarFoot, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Flex metatarsophalangeal and extend interphalangeal joints of the toes", "subtalar, midtarsal, metatarsophalangeal and interphalangeal joints", "Fusiform belly shortens up to 45% peak profile; proximal 10% / distal 20% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "abductor_hallucis,flexor_digitorum_brevis,abductor_digiti_minimi_pedis,quadratus_plantae"},
        {"flexor_hallucis_brevis", MuscleCompartment::PlantarFoot, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Flexes the hallux at the metatarsophalangeal joint", "subtalar, midtarsal, metatarsophalangeal and interphalangeal joints", "Fusiform belly shortens up to 50% peak profile; proximal 10% / distal 16% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "abductor_hallucis,flexor_digitorum_brevis,abductor_digiti_minimi_pedis,quadratus_plantae"},
        {"adductor_hallucis", MuscleCompartment::PlantarFoot, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Adducts the hallux across the forefoot", "subtalar, midtarsal, metatarsophalangeal and interphalangeal joints", "Convergent belly shortens up to 48% peak profile; proximal 10% / distal 16% tendon zones stay bone-fixed; 10% aponeurotic cover; origin/insertion frames blend along route", "abductor_hallucis,flexor_digitorum_brevis,abductor_digiti_minimi_pedis,quadratus_plantae"},
        {"flexor_digiti_minimi_brevis_pedis", MuscleCompartment::PlantarFoot, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Flexes the fifth toe", "subtalar, midtarsal, metatarsophalangeal and interphalangeal joints", "Fusiform belly shortens up to 50% peak profile; proximal 10% / distal 16% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "abductor_hallucis,flexor_digitorum_brevis,abductor_digiti_minimi_pedis,quadratus_plantae"},
        {"plantar_interossei", MuscleCompartment::PlantarFoot, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Adduct and stabilise the toes", "subtalar, midtarsal, metatarsophalangeal and interphalangeal joints", "Unipennate belly shortens up to 48% peak profile; proximal 12% / distal 18% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "abductor_hallucis,flexor_digitorum_brevis,abductor_digiti_minimi_pedis,quadratus_plantae"},
        {"dorsal_interossei_pedis", MuscleCompartment::PlantarFoot, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Abduct and stabilise the toes", "subtalar, midtarsal, metatarsophalangeal and interphalangeal joints", "Bipennate belly shortens up to 48% peak profile; proximal 12% / distal 18% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "abductor_hallucis,flexor_digitorum_brevis,abductor_digiti_minimi_pedis,quadratus_plantae"},
        {"diaphragm", MuscleCompartment::Respiration, MuscleAttachmentType::Aponeurosis, MuscleAttachmentType::DirectMuscular, "Descends on inspiration to enlarge the thoracic cavity", "costovertebral, sternocostal and sternoclavicular joints", "Convergent belly shortens up to 48% peak profile; proximal 10% / distal 10% tendon zones stay bone-fixed; 45% aponeurotic cover; origin/insertion frames blend along route", "intercostales_interni,transversus_thoracis"},
        {"procerus", MuscleCompartment::FacialExpression, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::DirectMuscular, "Wrinkles the bridge of the nose", "facial skeleton and modiolus / orbital margin", "ParallelStrap belly shortens up to 50% peak profile; proximal 6% / distal 8% tendon zones stay bone-fixed; 0% aponeurotic cover; origin/insertion frames blend along route", "orbicularis_oculi,zygomaticus_major,zygomaticus_minor,risorius"},
        {"puborectalis", MuscleCompartment::PelvicFloor, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Maintains the anorectal angle and supports urinary/fecal continence", "sacroiliac, coccygeal and pubic symphyseal pelvic-floor sling", "ParallelStrap belly shortens up to 50% peak profile; proximal 10% / distal 10% tendon zones stay bone-fixed; 5% aponeurotic cover; origin/insertion frames blend along route", "pubococcygeus,iliococcygeus,coccygeus,obturator_internus"},
        {"pubococcygeus", MuscleCompartment::PelvicFloor, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Elevates the pelvic floor and supports the pelvic viscera", "pubic symphyseal and coccygeal pelvic-floor attachments", "ParallelStrap belly shortens up to 50% peak profile; proximal 10% / distal 10% tendon zones stay bone-fixed; 5% aponeurotic cover; origin/insertion frames blend along route", "puborectalis,iliococcygeus,coccygeus,obturator_internus"},
        {"iliococcygeus", MuscleCompartment::PelvicFloor, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Aponeurosis, "Tenses the levator plate and closes the posterior pelvic floor", "iliac and coccygeal pelvic-floor attachments", "ParallelStrap belly shortens up to 48% peak profile; proximal 10% / distal 12% tendon zones stay bone-fixed; 10% aponeurotic cover; origin/insertion frames blend along route", "puborectalis,pubococcygeus,coccygeus,obturator_internus"},
        {"coccygeus", MuscleCompartment::PelvicFloor, MuscleAttachmentType::DirectMuscular, MuscleAttachmentType::Tendon, "Stabilises the coccyx and completes the posterior pelvic diaphragm", "sacroiliac, sacrococcygeal and ischial-spine attachments", "ParallelStrap belly shortens up to 46% peak profile; proximal 10% / distal 12% tendon zones stay bone-fixed; 6% aponeurotic cover; origin/insertion frames blend along route", "iliococcygeus,pubococcygeus,piriformis,obturator_internus"},
    };
    return specs;
}

const MuscleAnatomySpec* findAnatomySpec(const std::string& base) {
    for (const MuscleAnatomySpec& spec : anatomySpecs()) {
        if (base == spec.id) return &spec;
    }
    return nullptr;
}

std::vector<std::string> splitCsv(const char* text) {
    std::vector<std::string> out;
    if (!text) return out;
    std::string current;
    for (const char* p = text; *p; ++p) {
        if (*p == ',') {
            if (!current.empty()) out.push_back(current);
            current.clear();
        } else {
            current.push_back(*p);
        }
    }
    if (!current.empty()) out.push_back(current);
    return out;
}

// Uniform Catmull-Rom through the explicit anatomical waypoints (origin,
// muscle-specific intermediate guides, insertion). Endpoints are exact; the
// route never relies on a shared sinusoidal bow.
std::vector<glm::vec3> catmullRomRoute(const std::vector<glm::vec3>& control,
                                       int sampleCount) {
    std::vector<glm::vec3> path;
    if (control.size() < 2 || sampleCount < 2) {
        return control;
    }
    const int n = static_cast<int>(control.size());
    const auto at = [&](int i) -> const glm::vec3& {
        return control[static_cast<size_t>(std::clamp(i, 0, n - 1))];
    };
    path.reserve(static_cast<size_t>(sampleCount));
    for (int i = 0; i < sampleCount; ++i) {
        const float u = static_cast<float>(i) /
                        static_cast<float>(sampleCount - 1);
        const float scaled = u * static_cast<float>(n - 1);
        const int seg = std::min(static_cast<int>(scaled), n - 2);
        const float f = scaled - static_cast<float>(seg);
        const glm::vec3& p0 = at(seg - 1);
        const glm::vec3& p1 = at(seg);
        const glm::vec3& p2 = at(seg + 1);
        const glm::vec3& p3 = at(seg + 2);
        const float f2 = f * f;
        const float f3 = f2 * f;
        path.push_back(0.5f * (2.0f * p1 + (-p0 + p2) * f +
                               (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * f2 +
                               (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * f3));
    }
    path.front() = control.front();
    path.back() = control.back();
    return path;
}

// Muscle-specific rest cross-section profile generated from explicit peak,
// width, end-taper, segmentation and belly-length parameters. Tendinous
// intersections (rectus abdominis) and asymmetric peaks are represented
// directly in the profile rather than by one capsule-shaped envelope.
std::vector<float> makeMuscleProfile(const MuscleMorphologySpec& spec,
                                     float bellyLengthScale) {
    constexpr int kSamples = 9;
    std::vector<float> profile;
    profile.reserve(kSamples);
    const float peak = std::clamp(spec.peak, 0.25f, 0.75f);
    const float scale = std::clamp(bellyLengthScale, 0.75f, 1.30f);
    for (int i = 0; i < kSamples; ++i) {
        const float t = static_cast<float>(i) /
                        static_cast<float>(kSamples - 1);
        const float q = t <= peak ? t / peak : (1.0f - t) / (1.0f - peak);
        const float bell = std::sin(glm::half_pi<float>() *
                                    std::clamp(q, 0.0f, 1.0f));
        const float endRadius = t <= peak ? spec.proximalRadius
                                          : spec.distalRadius;
        const float exponent = 1.0f / std::max(0.55f,
            spec.width * (0.88f + 0.12f * scale));
        float r = glm::mix(endRadius, 1.0f,
                           std::pow(std::max(bell, 0.0f), exponent));
        if (spec.segmentation > 0.0f) {
            const float centers[3] = {0.25f, 0.50f, 0.75f};
            for (float c : centers) {
                const float d = (t - c) / 0.036f;
                r *= 1.0f - spec.segmentation * 0.58f * std::exp(-d * d);
            }
        }
        profile.push_back(std::max(r, 0.06f));
    }
    return profile;
}

std::vector<glm::vec3> makeAnatomicalPath(
    const std::string& id, const glm::vec3& origin,
    const glm::vec3& insertion, CharacterRegion region, float sideSign) {
    const std::string base = muscleBaseId(id);
    const MuscleRouteSpec* route = findAnatomicalRoute(base);
    if (!route || route->guides.empty()) {
        // Every catalogue muscle has an explicit route table entry; keep a
        // conservative direct chord as a defensive fallback if a future entry
        // is added without waypoints (validation tests reject it).
        return {origin, glm::mix(origin, insertion, 0.5f), insertion};
    }
    std::vector<glm::vec3> control;
    control.reserve(route->guides.size() + 2);
    control.push_back(origin);
    for (const glm::vec3& guide : route->guides) {
        const glm::vec3 design = sideSign < 0.0f ? mirrorPoint(guide) : guide;
        control.push_back(CharacterSkeleton::calibratedRegionPoint(region,
                                                                   design));
    }
    control.push_back(insertion);
    const int samples = std::clamp<int>(
        static_cast<int>(control.size()) * 2 - 1, 7, 11);
    return catmullRomRoute(control, samples);
}

float estimateVolume(const std::vector<glm::vec3>& path, float radius,
                     const std::vector<float>& profile) {
    float length = 0.0f;
    for (size_t i = 1; i < path.size(); ++i)
        length += glm::length(path[i] - path[i - 1]);
    float meanSquare = 0.0f;
    for (float r : profile) meanSquare += r * r;
    meanSquare /= static_cast<float>(profile.size());
    return std::max(1.0e-7f,
                    length * glm::pi<float>() * radius * radius * meanSquare);
}

void addOne(std::vector<MuscleDefinition>& out, const std::string& id,
            const std::string& display, CharacterRegion region,
            const std::array<glm::mat4, kCharacterBoneCount>& restWorld,
            CharacterBoneId originBone, const glm::vec3& originWorld,
            CharacterBoneId insertionBone, const glm::vec3& insertionWorld,
            float radius, ProfileKind profile, uint32_t depth,
            const glm::vec3& bow, float contraction, float pennationDeg) {
    MuscleDefinition def;
    def.id = id;
    def.displayName = display;
    def.region = region;
    def.layer = AnatomicalLayer::Muscle;
    def.depthLayer = depth;
    def.originBone = originBone;
    def.insertionBone = insertionBone;
    const glm::vec3 calibratedOrigin =
        CharacterSkeleton::calibratedRestPoint(originBone, originWorld);
    const glm::vec3 calibratedInsertion =
        CharacterSkeleton::calibratedRestPoint(insertionBone, insertionWorld);
    def.originLocal = toBoneLocal(restWorld, originBone, calibratedOrigin);
    def.insertionLocal = toBoneLocal(restWorld, insertionBone, calibratedInsertion);
    (void)bow;
    const float sideSign = pathSideSign(id);
    const std::string base = muscleBaseId(id);
    const MuscleRouteSpec* route = findAnatomicalRoute(base);
    const MuscleMorphologySpec* morph = findMorphologySpec(base);
    def.restPath = makeAnatomicalPath(id, calibratedOrigin, calibratedInsertion,
                                      region, sideSign);
    if (!route || !morph) {
        // Defensive fallback (validation rejects an incomplete catalogue).
        def.architecture = architectureForProfile(profile);
        def.bellyProfile = profileFor(profile);
        def.fiberDirection = glm::normalize(
            calibratedInsertion - calibratedOrigin + glm::vec3(1.0e-6f));
        def.originAttachmentExtent = glm::vec3(0.006f);
        def.insertionAttachmentExtent = glm::vec3(0.006f);
        def.proximalTendonFraction = 0.10f;
        def.distalTendonFraction = 0.12f;
        def.aponeurosisFraction = 0.0f;
        def.fiberAngleDeg = pennationDeg;
    } else {
        def.architecture = morph->architecture;
        def.bellyProfile = makeMuscleProfile(*morph, 1.0f);
        def.originAttachmentExtent = morph->originExtent;
        def.insertionAttachmentExtent = morph->insertionExtent;
        def.proximalTendonFraction = morph->proximalTendon;
        def.distalTendonFraction = morph->distalTendon;
        def.aponeurosisFraction = morph->aponeurosis;
        def.fiberAngleDeg = morph->pennationDeg;
        const size_t mid = def.restPath.size() / 2;
        glm::vec3 tangent = def.restPath[std::min(mid + 1,
                                                   def.restPath.size() - 1)] -
                            def.restPath[mid > 0 ? mid - 1 : 0];
        if (glm::length(tangent) < 1.0e-5f)
            tangent = calibratedInsertion - calibratedOrigin;
        tangent = glm::length(tangent) > 1.0e-5f
            ? glm::normalize(tangent) : glm::vec3(0.0f, 1.0f, 0.0f);
        def.fiberDirection = tangent;
        if (def.fiberAngleDeg > 0.5f) {
            glm::vec3 lateral = glm::cross(tangent, glm::vec3(0.0f, 0.0f, 1.0f));
            if (glm::length(lateral) < 1.0e-4f)
                lateral = glm::cross(tangent, glm::vec3(0.0f, 1.0f, 0.0f));
            if (glm::length(lateral) > 1.0e-4f) {
                lateral = glm::normalize(lateral) * sideSign;
                const float angle = glm::radians(def.fiberAngleDeg);
                def.fiberDirection = glm::normalize(
                    std::cos(angle) * tangent + std::sin(angle) * lateral);
            }
        }
    }
    const MuscleAnatomySpec* anatomy = findAnatomySpec(base);
    if (anatomy) {
        def.compartment = anatomy->compartment;
        def.originAttachment = anatomy->originAttachment;
        def.insertionAttachment = anatomy->insertionAttachment;
        def.functionalRole = anatomy->functionalRole;
        def.deformationBehavior = anatomy->deformationBehavior;
        def.associatedJoints = splitCsv(anatomy->associatedJoints);
        def.neighboringMuscles = splitCsv(anatomy->neighbors);
        def.associatedBones.push_back(originBone);
        if (insertionBone != originBone)
            def.associatedBones.push_back(insertionBone);
    } else {
        def.compartment = MuscleCompartment::Scalp;
        def.functionalRole = display;
        def.deformationBehavior =
            "kinematic belly shortening with bone-fixed tendon transitions";
        def.associatedJoints.push_back("skeletal attachment joints");
        def.neighboringMuscles.push_back(base);
        def.associatedBones.push_back(originBone);
        if (insertionBone != originBone)
            def.associatedBones.push_back(insertionBone);
    }
    def.baseRadius = radius * CharacterSkeleton::statureScale();
    def.volumeM3 = estimateVolume(def.restPath, radius, def.bellyProfile);
    def.contractionRange = contraction;
    def.stretchRange = contraction > 0.27f ? 0.18f : 0.12f;
    def.relaxBulge = 0.10f + 0.05f * def.aponeurosisFraction;
    def.restingActivation = 0.06f;
    out.push_back(std::move(def));
}

void addBilateral(std::vector<MuscleDefinition>& out, const char* base,
                  const char* display, CharacterRegion regionLeft,
                  const std::array<glm::mat4, kCharacterBoneCount>& restWorld,
                  CharacterBoneId originBoneLeft, const glm::vec3& originWorld,
                  CharacterBoneId insertionBoneLeft,
                  const glm::vec3& insertionWorld, float radius,
                  ProfileKind profile, uint32_t depth, const glm::vec3& bow,
                  float contraction = 0.30f, float pennationDeg = 0.0f) {
    addOne(out, std::string("muscle.") + base + ".left",
           std::string(display) + " Left", regionLeft, restWorld,
           originBoneLeft, originWorld, insertionBoneLeft, insertionWorld,
           radius, profile, depth, bow, contraction, pennationDeg);
    addOne(out, std::string("muscle.") + base + ".right",
           std::string(display) + " Right", mirrorRegion(regionLeft),
           restWorld, mirrorBone(originBoneLeft), mirrorPoint(originWorld),
           mirrorBone(insertionBoneLeft), mirrorPoint(insertionWorld), radius,
           profile, depth, mirrorPoint(bow), contraction, pennationDeg);
}

void addMidline(std::vector<MuscleDefinition>& out, const char* id,
                const char* display, CharacterRegion region,
                const std::array<glm::mat4, kCharacterBoneCount>& restWorld,
                CharacterBoneId originBone, const glm::vec3& originWorld,
                CharacterBoneId insertionBone, const glm::vec3& insertionWorld,
                float radius, ProfileKind profile, uint32_t depth,
                const glm::vec3& bow, float contraction = 0.26f) {
    addOne(out, std::string("muscle.") + id, display, region, restWorld,
           originBone, originWorld, insertionBone, insertionWorld, radius,
           profile, depth, bow, contraction, 0.0f);
}


void refineShoulderGirdleAttachments(
    std::vector<MuscleDefinition>& out,
    const std::array<glm::mat4, kCharacterBoneCount>& restWorld,
    const CharacterShoulderGirdleLandmarks::Layout& layout) {
    const auto sideFor = [&](const std::string& id)
        -> const CharacterShoulderGirdleLandmarks::Side& {
        const bool right = id.size() >= 7u &&
            id.compare(id.size() - 6u, 6u, ".right") == 0;
        return layout.sides[right ? 1u : 0u];
    };
    const auto snap = [&](MuscleDefinition& m, const glm::vec3* newOrigin,
                          const glm::vec3* newInsertion) {
        const glm::vec3 oldOrigin = glm::vec3(
            restWorld[static_cast<size_t>(m.originBone)] *
            glm::vec4(m.originLocal, 1.0f));
        const glm::vec3 oldInsertion = glm::vec3(
            restWorld[static_cast<size_t>(m.insertionBone)] *
            glm::vec4(m.insertionLocal, 1.0f));
        const glm::vec3 origin = newOrigin ? *newOrigin : oldOrigin;
        const glm::vec3 insertion = newInsertion ? *newInsertion : oldInsertion;
        if (newOrigin) {
            m.originLocal = glm::vec3(
                glm::inverse(restWorld[static_cast<size_t>(m.originBone)]) *
                glm::vec4(origin, 1.0f));
        }
        if (newInsertion) {
            m.insertionLocal = glm::vec3(
                glm::inverse(restWorld[static_cast<size_t>(m.insertionBone)]) *
                glm::vec4(insertion, 1.0f));
        }
        if (m.restPath.size() < 2u) return;
        const size_t n = m.restPath.size();
        for (size_t i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) /
                            static_cast<float>(n - 1u);
            m.restPath[i] += (1.0f - t) * (origin - oldOrigin) +
                             t * (insertion - oldInsertion);
        }
        m.restPath.front() = origin;
        m.restPath.back() = insertion;

    };
    for (MuscleDefinition& m : out) {
        const std::string base = muscleBaseId(m.id);
        const auto& side = sideFor(m.id);
        if (base == "pectoralis_major") {
            snap(m, nullptr, &side.pectoralisMajorInsertion);
        } else if (base == "pectoralis_major_clavicular") {
            snap(m, &side.pectoralisMajorClavicleOrigin,
                 &side.pectoralisMajorInsertion);
        } else if (base == "pectoralis_major_sternocostal") {
            const glm::vec3 sternumPoint = layout.sternumRest +
                glm::vec3(side.sx * 0.010f * layout.base, 0.0f, 0.0f);
            snap(m, &sternumPoint, &side.pectoralisMajorInsertion);
        } else if (base == "pectoralis_major_abdominal") {
            snap(m, nullptr, &side.pectoralisMajorInsertion);
        } else if (base == "pectoralis_minor") {
            snap(m, &side.pectoralisMinorOrigin,
                 &side.pectoralisMinorInsertion);
        } else if (base == "deltoid_anterior") {
            snap(m, &side.deltoidClavicleOrigin, &side.deltoidInsertion);
        } else if (base == "deltoid_lateral") {
            snap(m, &side.deltoidAcromionOrigin, &side.deltoidInsertion);
        } else if (base == "deltoid_posterior") {
            snap(m, &side.deltoidSpineOrigin, &side.deltoidInsertion);
        } else if (base == "trapezius") {
            snap(m, nullptr, &side.acromionBase);
        } else if (base == "trapezius_transversus") {
            snap(m, nullptr, &side.spineMid);
        } else if (base == "trapezius_ascendens") {
            snap(m, nullptr, &side.spineMedialRoot);
        } else if (base == "latissimus_dorsi") {
            snap(m, nullptr, &side.latissimusDorsiInsertion);
        } else if (base == "rhomboids" || base == "rhomboid_major") {
            snap(m, nullptr, &side.rhomboidMajorInsertion);
        } else if (base == "rhomboid_minor") {
            snap(m, nullptr, &side.rhomboidMinorInsertion);
        } else if (base == "serratus_anterior") {
            snap(m, &side.serratusAnteriorOrigin,
                 &side.serratusAnteriorInsertionMid);
        } else if (base == "levator_scapulae") {
            snap(m, nullptr, &side.levatorScapulaeInsertion);
        } else if (base == "subclavius") {
            const glm::vec3 inset = side.clavicleShaft[4] -
                glm::vec3(0.0f, side.clavicleThickness[4] * 0.55f, 0.0f);
            snap(m, &side.firstRibShaftContact, &inset);
        } else if (base == "supraspinatus") {
            const glm::vec3 origin = side.supraspinatusOrigin +
                glm::vec3(0.0f, 0.0f, 0.0027f * layout.base);
            snap(m, &origin, &side.supraspinatusInsertion);
        } else if (base == "infraspinatus") {
            const glm::vec3 origin = side.infraspinatusOrigin +
                glm::vec3(0.0f, 0.0f, 0.0027f * layout.base);
            snap(m, &origin, &side.infraspinatusInsertion);
        } else if (base == "subscapularis") {
            const glm::vec3 origin = side.subscapularisOrigin -
                glm::vec3(0.0f, 0.0f, 0.0027f * layout.base);
            snap(m, &origin, &side.subscapularisInsertion);
        } else if (base == "teres_minor") {
            const glm::vec3 origin = side.teresMinorOrigin +
                glm::vec3(0.0f, 0.0f, 0.0015f * layout.base);
            snap(m, &origin, &side.teresMinorInsertion);
        } else if (base == "teres_major") {
            snap(m, &side.teresMajorOrigin, &side.teresMajorInsertion);
        } else if (base == "biceps_long_head") {
            snap(m, &side.bicepsLongHeadOrigin, nullptr);
        } else if (base == "biceps_short_head") {
            snap(m, &side.bicepsShortHeadOrigin, nullptr);
        } else if (base == "coracobrachialis") {
            snap(m, &side.coracobrachialisOrigin,
                 &side.coracobrachialisInsertion);
        } else if (base == "triceps_long_head") {
            snap(m, &side.tricepsLongHeadOrigin, nullptr);
        }
    }
}
int upperLimbDigitFromBone(CharacterBoneId bone) {
    switch (bone) {
        case CharacterBoneId::LeftMetacarpal1:
        case CharacterBoneId::LeftThumbProximal:
        case CharacterBoneId::LeftThumbDistal:
        case CharacterBoneId::RightMetacarpal1:
        case CharacterBoneId::RightThumbProximal:
        case CharacterBoneId::RightThumbDistal:
            return 0;
        case CharacterBoneId::LeftMetacarpal2:
        case CharacterBoneId::LeftIndexProximal:
        case CharacterBoneId::LeftIndexMiddle:
        case CharacterBoneId::LeftIndexDistal:
        case CharacterBoneId::RightMetacarpal2:
        case CharacterBoneId::RightIndexProximal:
        case CharacterBoneId::RightIndexMiddle:
        case CharacterBoneId::RightIndexDistal:
            return 1;
        case CharacterBoneId::LeftMetacarpal3:
        case CharacterBoneId::LeftMiddleProximal:
        case CharacterBoneId::LeftMiddleMiddle:
        case CharacterBoneId::LeftMiddleDistal:
        case CharacterBoneId::RightMetacarpal3:
        case CharacterBoneId::RightMiddleProximal:
        case CharacterBoneId::RightMiddleMiddle:
        case CharacterBoneId::RightMiddleDistal:
            return 2;
        case CharacterBoneId::LeftMetacarpal4:
        case CharacterBoneId::LeftRingProximal:
        case CharacterBoneId::LeftRingMiddle:
        case CharacterBoneId::LeftRingDistal:
        case CharacterBoneId::RightMetacarpal4:
        case CharacterBoneId::RightRingProximal:
        case CharacterBoneId::RightRingMiddle:
        case CharacterBoneId::RightRingDistal:
            return 3;
        case CharacterBoneId::LeftMetacarpal5:
        case CharacterBoneId::LeftLittleProximal:
        case CharacterBoneId::LeftLittleMiddle:
        case CharacterBoneId::LeftLittleDistal:
        case CharacterBoneId::RightMetacarpal5:
        case CharacterBoneId::RightLittleProximal:
        case CharacterBoneId::RightLittleMiddle:
        case CharacterBoneId::RightLittleDistal:
            return 4;
        default:
            return -1;
    }
}

void refineUpperLimbAttachments(
    std::vector<MuscleDefinition>& out,
    const std::array<glm::mat4, kCharacterBoneCount>& restWorld,
    const CharacterUpperLimbLandmarks::Layout& layout) {
    const auto sideFor = [&](const std::string& id)
        -> const CharacterUpperLimbLandmarks::Side& {
        const bool right = id.size() >= 7u &&
            id.compare(id.size() - 6u, 6u, ".right") == 0;
        return layout.sides[right ? 1u : 0u];
    };
    const auto snap = [&](MuscleDefinition& m, const glm::vec3* newOrigin,
                          const glm::vec3* newInsertion) {
        const glm::vec3 oldOrigin = glm::vec3(
            restWorld[static_cast<size_t>(m.originBone)] *
            glm::vec4(m.originLocal, 1.0f));
        const glm::vec3 oldInsertion = glm::vec3(
            restWorld[static_cast<size_t>(m.insertionBone)] *
            glm::vec4(m.insertionLocal, 1.0f));
        const glm::vec3 origin = newOrigin ? *newOrigin : oldOrigin;
        const glm::vec3 insertion = newInsertion ? *newInsertion : oldInsertion;
        if (newOrigin) {
            m.originLocal = glm::vec3(
                glm::inverse(restWorld[static_cast<size_t>(m.originBone)]) *
                glm::vec4(origin, 1.0f));
        }
        if (newInsertion) {
            m.insertionLocal = glm::vec3(
                glm::inverse(restWorld[static_cast<size_t>(m.insertionBone)]) *
                glm::vec4(insertion, 1.0f));
        }
        if (m.restPath.size() < 2u) return;
        const size_t n = m.restPath.size();
        for (size_t i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) /
                            static_cast<float>(n - 1u);
            m.restPath[i] += (1.0f - t) * (origin - oldOrigin) +
                             t * (insertion - oldInsertion);
        }
        m.restPath.front() = origin;
        m.restPath.back() = insertion;
    };
    const float base = layout.base;
    for (MuscleDefinition& m : out) {
        const std::string baseId = muscleBaseId(m.id);
        const auto& s = sideFor(m.id);
        const float sx = s.sx;
        if (baseId == "biceps_long_head" || baseId == "biceps_short_head" ||
            baseId == "biceps_brachii") {
            snap(m, nullptr, &s.bicepsRadialTuberosity);
        } else if (baseId == "brachialis") {
            const glm::vec3 origin = glm::mix(
                s.shaftMid, s.elbowCenter, 0.55f) +
                glm::vec3(0.0f, 0.0f, 0.008f * base);
            snap(m, &origin, &s.brachialisUlnarTuberosity);
        } else if (baseId == "triceps_long_head") {
            snap(m, nullptr, &s.tricepsOlecranonInsertion);
        } else if (baseId == "triceps_lateral_head") {
            const glm::vec3 origin = glm::mix(s.shaftTop, s.shaftMid, 0.55f) +
                glm::vec3(sx * 0.006f * base, 0.020f * base,
                          -0.008f * base);
            snap(m, &origin, &s.tricepsOlecranonInsertion);
        } else if (baseId == "triceps_medial_head") {
            const glm::vec3 origin = glm::mix(s.shaftMid, s.elbowCenter,
                                               0.55f) +
                glm::vec3(-sx * 0.004f * base, 0.0f, -0.006f * base);
            snap(m, &origin, &s.tricepsOlecranonInsertion);
        } else if (baseId == "coracobrachialis") {
            const glm::vec3 insertion = glm::mix(
                s.shaftTop, s.shaftMid, 0.55f) +
                glm::vec3(-sx * 0.008f * base, 0.0f, 0.004f * base);
            snap(m, nullptr, &insertion);
        } else if (baseId == "pronator_teres") {
            snap(m, &s.pronatorTeresOrigin, &s.pronatorTeresInsertion);
        } else if (baseId == "forearm_flexor_carpi_radialis") {
            snap(m, &s.flexorCarpiRadialisOrigin,
                 &s.flexorCarpiRadialisInsertion);
        } else if (baseId == "palmaris_longus") {
            snap(m, &s.palmarisLongusOrigin, &s.palmarisLongusInsertion);
            if (m.restPath.size() >= 3u) {
                for (size_t i = 1u; i + 1u < m.restPath.size(); ++i)
                    m.restPath[i].z += 0.014f * base;
            }
        } else if (baseId == "forearm_flexor_carpi_ulnaris") {
            snap(m, &s.flexorCarpiUlnarisOrigin,
                 &s.flexorCarpiUlnarisInsertion);
        } else if (baseId == "forearm_flexor_digitorum_superficialis") {
            snap(m, &s.flexorDigitorumSuperficialisOrigin, nullptr);
        } else if (baseId == "forearm_flexor_digitorum_profundus") {
            snap(m, &s.flexorDigitorumProfundusOrigin, nullptr);
        } else if (baseId == "forearm_flexor_pollicis_longus") {
            snap(m, &s.flexorPollicisLongusOrigin,
                 &s.flexorPollicisLongusInsertion);
        } else if (baseId == "pronator_quadratus") {
            snap(m, &s.pronatorQuadratusOrigin,
                 &s.pronatorQuadratusInsertion);
        } else if (baseId == "brachioradialis") {
            snap(m, &s.brachioradialisOrigin,
                 &s.brachioradialisInsertion);
        } else if (baseId == "forearm_extensor_carpi_radialis_longus") {
            snap(m, &s.extensorCarpiRadialisLongusOrigin,
                 &s.extensorCarpiRadialisLongusInsertion);
        } else if (baseId == "forearm_extensor_carpi_radialis_brevis") {
            snap(m, &s.extensorCarpiRadialisBrevisOrigin,
                 &s.extensorCarpiRadialisBrevisInsertion);
            if (m.restPath.size() >= 3u) {
                for (size_t i = 1u; i + 1u < m.restPath.size(); ++i)
                    m.restPath[i].x += sx * 0.013f * base;
            }
        } else if (baseId == "forearm_extensor_digitorum") {
            snap(m, &s.extensorDigitorumOrigin, nullptr);
        } else if (baseId == "forearm_extensor_digiti_minimi") {
            snap(m, &s.extensorDigitiMinimiOrigin, nullptr);
        } else if (baseId == "forearm_extensor_carpi_ulnaris") {
            snap(m, &s.extensorCarpiUlnarisOrigin,
                 &s.extensorCarpiUlnarisInsertion);
        } else if (baseId == "supinator") {
            snap(m, &s.supinatorOrigin, &s.supinatorInsertion);
        } else if (baseId == "abductor_pollicis_longus") {
            snap(m, &s.abductorPollicisLongusOrigin,
                 &s.abductorPollicisLongusInsertion);
        } else if (baseId == "forearm_extensor_pollicis_brevis") {
            snap(m, &s.extensorPollicisBrevisOrigin,
                 &s.extensorPollicisBrevisInsertion);
        } else if (baseId == "forearm_extensor_pollicis_longus") {
            snap(m, &s.extensorPollicisLongusOrigin,
                 &s.extensorPollicisLongusInsertion);
        } else if (baseId == "extensor_indicis") {
            snap(m, &s.extensorIndicisOrigin,
                 &s.extensorIndicisInsertion);
        } else if (baseId == "abductor_pollicis_brevis") {
            snap(m, &s.thenarOrigin, &s.thenarInsertion);
        } else if (baseId == "flexor_pollicis_brevis") {
            const glm::vec3 origin = s.digits[0].metacarpalShaftCenter +
                glm::vec3(0.0f, 0.0f, 0.003f * base);
            snap(m, &origin, &s.thenarInsertion);
        } else if (baseId == "opponens_pollicis") {
            const glm::vec3 origin = s.digits[0].metacarpalBaseCenter;
            const glm::vec3 insertion = s.digits[0].metacarpalShaftCenter +
                glm::vec3(0.0f, 0.0f, 0.002f * base);
            snap(m, &origin, &insertion);
        } else if (baseId == "adductor_pollicis") {
            snap(m, &s.adductorPollicisOrigin,
                 &s.adductorPollicisInsertion);
        } else if (baseId == "abductor_digiti_minimi" ||
                   baseId == "flexor_digiti_minimi_brevis") {
            const glm::vec3 origin = s.digits[4].metacarpalShaftCenter +
                glm::vec3(-sx * 0.002f * base, 0.0f, -0.001f * base);
            const glm::vec3 insertion = s.digits[4].proximalBaseCenter +
                glm::vec3(-sx * 0.001f * base, 0.0f, 0.001f * base);
            snap(m, &origin, &insertion);
        } else if (baseId == "opponens_digiti_minimi") {
            const glm::vec3 origin = s.digits[4].metacarpalBaseCenter;
            const glm::vec3 insertion = s.digits[4].metacarpalShaftCenter +
                glm::vec3(-sx * 0.001f * base, 0.0f, 0.002f * base);
            snap(m, &origin, &insertion);
        } else if (baseId.rfind("lumbrical_", 0) == 0 ||
                   baseId.rfind("dorsal_interossei_", 0) == 0 ||
                   baseId.rfind("palmar_interossei_", 0) == 0) {
            const int originDigit = upperLimbDigitFromBone(m.originBone);
            const int insertionDigit = upperLimbDigitFromBone(m.insertionBone);
            const int od = originDigit >= 0 ? originDigit : 1;
            const int id = insertionDigit >= 0 ? insertionDigit : 1;
            const bool lumbrical = baseId.rfind("lumbrical_", 0) == 0;
            const bool dorsal = baseId.rfind("dorsal_", 0) == 0;
            const glm::vec3 origin = s.digits[static_cast<size_t>(od)]
                .metacarpalShaftCenter +
                glm::vec3(0.0f, 0.0f,
                          (lumbrical || !dorsal ? 0.0015f : -0.0015f) * base);
            const glm::vec3 insertion = s.digits[static_cast<size_t>(id)]
                .proximalBaseCenter +
                glm::vec3(0.0f, 0.0f,
                          (lumbrical || !dorsal ? -0.0012f : -0.0015f) * base);
            snap(m, &origin, &insertion);
        }
    }
    // Slight lateral bow of forearm bellies keeps the resting forearm skin
    // contour clear of the pelvis/hip skin while preserving exact origin and
    // insertion landmarks.
    for (MuscleDefinition& m : out) {
        if (m.region != CharacterRegion::LeftForearm &&
            m.region != CharacterRegion::RightForearm)
            continue;
        if (m.restPath.size() < 3u) continue;
        const auto& side = sideFor(m.id);
        for (size_t i = 1u; i + 1u < m.restPath.size(); ++i)
            m.restPath[i].x -= side.sx * 0.0030f * base;
    }
}


void refineLowerLimbAttachments(
    std::vector<MuscleDefinition>& out,
    const std::array<glm::mat4, kCharacterBoneCount>& restWorld,
    const CharacterLowerLimbLandmarks::Layout& layout) {
    const auto sideFor = [&](const std::string& id)
        -> const CharacterLowerLimbLandmarks::Side& {
        const bool right = id.size() >= 7u &&
            id.compare(id.size() - 6u, 6u, ".right") == 0;
        return layout.sides[right ? 1u : 0u];
    };
    const auto snap = [&](MuscleDefinition& m, const glm::vec3* newOrigin,
                          const glm::vec3* newInsertion) {
        const glm::vec3 oldOrigin = glm::vec3(
            restWorld[static_cast<size_t>(m.originBone)] *
            glm::vec4(m.originLocal, 1.0f));
        const glm::vec3 oldInsertion = glm::vec3(
            restWorld[static_cast<size_t>(m.insertionBone)] *
            glm::vec4(m.insertionLocal, 1.0f));
        const glm::vec3 origin = newOrigin ? *newOrigin : oldOrigin;
        const glm::vec3 insertion = newInsertion ? *newInsertion : oldInsertion;
        if (newOrigin) {
            m.originLocal = glm::vec3(
                glm::inverse(restWorld[static_cast<size_t>(m.originBone)]) *
                glm::vec4(origin, 1.0f));
        }
        if (newInsertion) {
            m.insertionLocal = glm::vec3(
                glm::inverse(restWorld[static_cast<size_t>(m.insertionBone)]) *
                glm::vec4(insertion, 1.0f));
        }
        if (m.restPath.size() < 2u) return;
        const size_t n = m.restPath.size();
        for (size_t i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) /
                            static_cast<float>(n - 1u);
            m.restPath[i] += (1.0f - t) * (origin - oldOrigin) +
                             t * (insertion - oldInsertion);
        }
        m.restPath.front() = origin;
        m.restPath.back() = insertion;
        const size_t mid = n / 2u;
        glm::vec3 tangent = m.restPath[std::min(mid + 1u, n - 1u)] -
                            m.restPath[mid > 0u ? mid - 1u : 0u];
        if (glm::length(tangent) < 1.0e-5f)
            tangent = insertion - origin;
        tangent = glm::length(tangent) > 1.0e-5f
            ? glm::normalize(tangent) : glm::vec3(0.0f, 1.0f, 0.0f);
        m.fiberDirection = tangent;
        if (m.fiberAngleDeg > 0.5f) {
            const float sideSign = pathSideSign(m.id);
            glm::vec3 lateral = glm::cross(
                tangent, glm::vec3(0.0f, 0.0f, 1.0f));
            if (glm::length(lateral) < 1.0e-4f)
                lateral = glm::cross(tangent, glm::vec3(0.0f, 1.0f, 0.0f));
            if (glm::length(lateral) > 1.0e-4f) {
                lateral = glm::normalize(lateral) * sideSign;
                const float angle = glm::radians(m.fiberAngleDeg);
                m.fiberDirection = glm::normalize(
                    std::cos(angle) * tangent + std::sin(angle) * lateral);
            }
        }
    };
    for (MuscleDefinition& m : out) {
        const std::string baseId = muscleBaseId(m.id);
        const auto& s = sideFor(m.id);
        if (baseId == "gluteus_maximus") snap(m, &s.gluteusMaximusOrigin, &s.gluteusMaximusInsertion);
        else if (baseId == "gluteus_medius") snap(m, &s.gluteusMediusOrigin, &s.gluteusMediusInsertion);
        else if (baseId == "gluteus_minimus") snap(m, &s.gluteusMinimusOrigin, &s.gluteusMinimusInsertion);
        else if (baseId == "tensor_fasciae_latae") snap(m, &s.tensorFasciaeLataeOrigin, &s.tensorFasciaeLataeInsertion);
        else if (baseId == "iliopsoas" || baseId == "psoas_major" || baseId == "iliacus") snap(m, &s.iliopsoasOrigin, &s.iliopsoasInsertion);
        else if (baseId == "piriformis") snap(m, &s.piriformisOrigin, &s.piriformisInsertion);
        else if (baseId == "obturator_internus") snap(m, &s.obturatorInternusOrigin, &s.obturatorInternusInsertion);
        else if (baseId == "obturator_externus") snap(m, &s.obturatorExternusOrigin, &s.obturatorExternusInsertion);
        else if (baseId == "gemellus_superior") snap(m, &s.superiorGemellusOrigin, &s.superiorGemellusInsertion);
        else if (baseId == "gemellus_inferior") snap(m, &s.inferiorGemellusOrigin, &s.inferiorGemellusInsertion);
        else if (baseId == "quadratus_femoris") snap(m, &s.quadratusFemorisOrigin, &s.quadratusFemorisInsertion);
        else if (baseId == "rectus_femoris") snap(m, &s.rectusFemorisOrigin, &s.rectusFemorisInsertion);
        else if (baseId == "vastus_lateralis") snap(m, &s.vastusLateralisOrigin, &s.vastusLateralisInsertion);
        else if (baseId == "vastus_medialis") snap(m, &s.vastusMedialisOrigin, &s.vastusMedialisInsertion);
        else if (baseId == "vastus_intermedius") snap(m, &s.vastusIntermediusOrigin, &s.vastusIntermediusInsertion);
        else if (baseId == "sartorius") {
            snap(m, &s.sartoriusOrigin, &s.sartoriusInsertion);
            if (m.restPath.size() >= 3u) {
                const size_t n = m.restPath.size();
                for (size_t i = 1u; i + 1u < n; ++i) {
                    const float t = static_cast<float>(i) /
                        static_cast<float>(n - 1u);
                    const float bow = std::sin(t * glm::pi<float>());
                    m.restPath[i] = glm::mix(s.sartoriusOrigin,
                                             s.sartoriusInsertion, t) +
                        glm::vec3(s.sx * 0.030f * layout.base * bow,
                                  0.0f, 0.025f * layout.base * bow);
                }
            }
        }
        else if (baseId == "gracilis") snap(m, &s.gracilisOrigin, &s.gracilisInsertion);
        else if (baseId == "pectineus") snap(m, &s.pectineusOrigin, &s.pectineusInsertion);
        else if (baseId == "adductor_longus") snap(m, &s.adductorLongusOrigin, &s.adductorLongusInsertion);
        else if (baseId == "adductor_brevis") snap(m, &s.adductorBrevisOrigin, &s.adductorBrevisInsertion);
        else if (baseId == "adductor_magnus") snap(m, &s.adductorMagnusOrigin, &s.adductorMagnusInsertion);
        else if (baseId == "biceps_femoris" || baseId == "biceps_femoris_long_head") snap(m, &s.bicepsFemorisLongOrigin, &s.bicepsFemorisLongInsertion);
        else if (baseId == "biceps_femoris_short_head") snap(m, &s.bicepsFemorisShortOrigin, &s.bicepsFemorisShortInsertion);
        else if (baseId == "semitendinosus") snap(m, &s.semitendinosusOrigin, &s.semitendinosusInsertion);
        else if (baseId == "semimembranosus") snap(m, &s.semimembranosusOrigin, &s.semimembranosusInsertion);
        else if (baseId == "popliteus") snap(m, &s.popliteusOrigin, &s.popliteusInsertion);
        else if (baseId == "tibialis_anterior") snap(m, &s.tibialisAnteriorOrigin, &s.tibialisAnteriorInsertion);
        else if (baseId == "extensor_hallucis_longus") snap(m, &s.extensorHallucisLongusOrigin, &s.extensorHallucisLongusInsertion);
        else if (baseId == "extensor_digitorum_longus") snap(m, &s.extensorDigitorumLongusOrigin, &s.extensorDigitorumLongusInsertion);
        else if (baseId == "peroneus_longus") snap(m, &s.fibularisLongusOrigin, &s.fibularisLongusInsertion);
        else if (baseId == "peroneus_brevis") snap(m, &s.fibularisBrevisOrigin, &s.fibularisBrevisInsertion);
        else if (baseId == "gastrocnemius_medialis") snap(m, &s.gastrocnemiusMedialisOrigin, &s.gastrocnemiusMedialisInsertion);
        else if (baseId == "gastrocnemius_lateralis") snap(m, &s.gastrocnemiusLateralisOrigin, &s.gastrocnemiusLateralisInsertion);
        else if (baseId == "soleus") snap(m, &s.soleusOrigin, &s.soleusInsertion);
        else if (baseId == "plantaris") snap(m, &s.plantarisOrigin, &s.plantarisInsertion);
        else if (baseId == "tibialis_posterior") snap(m, &s.tibialisPosteriorOrigin, &s.tibialisPosteriorInsertion);
        else if (baseId == "flexor_hallucis_longus") snap(m, &s.flexorHallucisLongusOrigin, &s.flexorHallucisLongusInsertion);
        else if (baseId == "flexor_digitorum_longus") snap(m, &s.flexorDigitorumLongusOrigin, &s.flexorDigitorumLongusInsertion);
        else if (baseId == "extensor_digitorum_brevis") snap(m, &s.extensorDigitorumBrevisOrigin, &s.extensorDigitorumBrevisInsertion);
        else if (baseId == "extensor_hallucis_brevis") snap(m, &s.extensorHallucisBrevisOrigin, &s.extensorHallucisBrevisInsertion);
        else if (baseId == "abductor_hallucis") snap(m, &s.abductorHallucisOrigin, &s.abductorHallucisInsertion);
        else if (baseId == "flexor_digitorum_brevis") snap(m, &s.flexorDigitorumBrevisOrigin, &s.flexorDigitorumBrevisInsertion);
        else if (baseId == "abductor_digiti_minimi_pedis") snap(m, &s.abductorDigitiMinimiOrigin, &s.abductorDigitiMinimiInsertion);
        else if (baseId == "quadratus_plantae") snap(m, &s.quadratusPlantaeOrigin, &s.quadratusPlantaeInsertion);
        else if (baseId == "lumbricals_pedis") snap(m, &s.lumbricalsOrigin, &s.lumbricalsInsertion);
        else if (baseId == "plantar_interossei") snap(m, &s.plantarInterosseiOrigin, &s.plantarInterosseiInsertion);
        else if (baseId == "dorsal_interossei_pedis") snap(m, &s.dorsalInterosseiOrigin, &s.dorsalInterosseiInsertion);
        else if (baseId == "flexor_hallucis_brevis") snap(m, &s.flexorHallucisBrevisOrigin, &s.flexorHallucisBrevisInsertion);
        else if (baseId == "adductor_hallucis") snap(m, &s.adductorHallucisOrigin, &s.adductorHallucisInsertion);
        else if (baseId == "flexor_digiti_minimi_brevis_pedis") snap(m, &s.flexorDigitiMinimiBrevisOrigin, &s.flexorDigitiMinimiBrevisInsertion);
    }
}

}  // namespace

std::vector<MuscleDefinition> MuscleCatalogue::createDefaultHuman() {
    CharacterSkeleton skeleton;
    const auto restWorld = skeleton.restWorld();
    std::vector<MuscleDefinition> out;
    out.reserve(140);

    // ── Torso / pectoral girdle ─────────────────────────────────────────
    addBilateral(out, "pectoralis_major", "Pectoralis Major (Distal Fan)",
                 CharacterRegion::Thorax, restWorld,
                 CharacterBoneId::Sternum, {0.025f, 1.46f, 0.105f},
                 CharacterBoneId::LeftHumerus, {0.188f, 1.435f, 0.028f},
                 0.022f, ProfileKind::Convergent, 1, {0.0f, 0.025f, 0.018f});
    addBilateral(out, "pectoralis_minor", "Pectoralis Minor",
                 CharacterRegion::Thorax, restWorld,
                 CharacterBoneId::LeftRibsUpper, {0.075f, 1.385f, 0.07f},
                 CharacterBoneId::LeftScapula, {0.135f, 1.465f, 0.03f},
                 0.017f, ProfileKind::Convergent, 2, {0.0f, 0.01f, 0.015f});
    addBilateral(out, "deltoid_anterior", "Deltoid Anterior",
                 CharacterRegion::LeftUpperArm, restWorld,
                 CharacterBoneId::LeftClavicle, {0.17f, 1.50f, 0.032f},
                 CharacterBoneId::LeftHumerus, {0.228f, 1.345f, 0.0f},
                 0.030f, ProfileKind::Convergent, 0, {0.018f, 0.0f, 0.012f});
    addBilateral(out, "deltoid_lateral", "Deltoid Lateral",
                 CharacterRegion::LeftUpperArm, restWorld,
                 CharacterBoneId::LeftScapula, {0.232f, 1.505f, 0.0f},
                 CharacterBoneId::LeftHumerus, {0.236f, 1.335f, 0.0f},
                 0.032f, ProfileKind::Pennate, 0, {0.02f, 0.0f, 0.0f}, 0.28f, 12.0f);
    addBilateral(out, "deltoid_posterior", "Deltoid Posterior",
                 CharacterRegion::LeftUpperArm, restWorld,
                 CharacterBoneId::LeftScapula, {0.16f, 1.48f, -0.065f},
                 CharacterBoneId::LeftHumerus, {0.222f, 1.355f, -0.005f},
                 0.027f, ProfileKind::Convergent, 0, {-0.01f, 0.0f, -0.015f});
    addBilateral(out, "trapezius", "Trapezius Descending (Upper)",
                 CharacterRegion::Thorax, restWorld,
                 CharacterBoneId::Skull, {0.028f, 1.62f, -0.035f},
                 CharacterBoneId::LeftScapula, {0.165f, 1.48f, -0.062f},
                 0.030f, ProfileKind::Convergent, 0, {0.02f, 0.03f, 0.03f});
    addBilateral(out, "trapezius_transversus",
                 "Trapezius Transverse (Middle)", CharacterRegion::Thorax,
                 restWorld, CharacterBoneId::Thoracic1,
                 {0.016f, 1.52f, -0.072f}, CharacterBoneId::LeftScapula,
                 {0.16f, 1.482f, -0.066f}, 0.027f, ProfileKind::Convergent, 0,
                 {0.02f, 0.02f, 0.02f});
    addBilateral(out, "trapezius_ascendens",
                 "Trapezius Ascending (Lower)", CharacterRegion::Thorax,
                 restWorld, CharacterBoneId::Thoracic3,
                 {0.022f, 1.36f, -0.086f}, CharacterBoneId::LeftScapula,
                 {0.132f, 1.452f, -0.072f}, 0.025f, ProfileKind::Convergent, 0,
                 {0.02f, 0.02f, 0.02f});
    addBilateral(out, "latissimus_dorsi", "Latissimus Dorsi",
                 CharacterRegion::Thorax, restWorld,
                 CharacterBoneId::Lumbar3, {0.055f, 1.19f, -0.082f},
                 CharacterBoneId::LeftHumerus, {0.205f, 1.43f, 0.005f},
                 0.042f, ProfileKind::Convergent, 0, {0.03f, 0.02f, -0.02f});
    addBilateral(out, "rhomboids", "Rhomboids (Deep Aponeurosis)",
                 CharacterRegion::Thorax, restWorld,
                 CharacterBoneId::Thoracic2, {0.015f, 1.42f, -0.085f},
                 CharacterBoneId::LeftScapula, {0.115f, 1.45f, -0.09f},
                 0.010f, ProfileKind::Strap, 2, {0.0f, 0.0f, -0.012f});
    addBilateral(out, "serratus_anterior", "Serratus Anterior",
                 CharacterRegion::Thorax, restWorld,
                 CharacterBoneId::LeftRibsUpper, {0.115f, 1.385f, 0.035f},
                 CharacterBoneId::LeftScapula, {0.135f, 1.445f, -0.06f},
                 0.014f, ProfileKind::Strap, 1, {0.025f, 0.015f, 0.02f});
    addBilateral(out, "intercostales_externi", "External Intercostals",
                 CharacterRegion::Thorax, restWorld,
                 CharacterBoneId::LeftRibsUpper, {0.125f, 1.36f, -0.02f},
                 CharacterBoneId::Sternum, {0.045f, 1.29f, 0.10f},
                 0.014f, ProfileKind::Strap, 1, {0.02f, 0.0f, 0.02f},
                 0.14f);
    addBilateral(out, "intercostales_interni", "Internal Intercostals",
                 CharacterRegion::Thorax, restWorld,
                 CharacterBoneId::LeftRibsLower, {0.118f, 1.325f, -0.02f},
                 CharacterBoneId::Sternum, {0.042f, 1.275f, 0.095f},
                 0.012f, ProfileKind::Strap, 2, {0.015f, 0.0f, 0.018f},
                 0.14f);
    addBilateral(out, "erector_spinae", "Erector Spinae",
                 CharacterRegion::Thorax, restWorld,
                 CharacterBoneId::Sacrum, {0.035f, 0.94f, -0.06f},
                 CharacterBoneId::Thoracic3, {0.04f, 1.43f, -0.075f},
                 0.024f, ProfileKind::Strap, 2, {0.0f, 0.0f, -0.015f});
    addBilateral(out, "rectus_abdominis", "Rectus Abdominis",
                 CharacterRegion::Abdomen, restWorld,
                 CharacterBoneId::Pelvis, {0.032f, 0.94f, 0.078f},
                 CharacterBoneId::LeftRibsLower, {0.038f, 1.37f, 0.095f},
                 0.023f, ProfileKind::Strap, 0, {0.0f, 0.0f, 0.012f});
    addBilateral(out, "obliques_external", "External Oblique",
                 CharacterRegion::Abdomen, restWorld,
                 CharacterBoneId::LeftRibsLower, {0.095f, 1.32f, 0.042f},
                 CharacterBoneId::Pelvis, {0.10f, 0.965f, 0.032f},
                 0.026f, ProfileKind::Convergent, 0, {0.025f, 0.0f, 0.03f});
    addBilateral(out, "obliques_internal", "Internal Oblique",
                 CharacterRegion::Abdomen, restWorld,
                 CharacterBoneId::Pelvis, {0.072f, 0.98f, 0.022f},
                 CharacterBoneId::LeftRibsLower, {0.078f, 1.315f, 0.052f},
                 0.020f, ProfileKind::Convergent, 1, {0.02f, 0.0f, 0.02f});
    addBilateral(out, "transversus_abdominis", "Transversus Abdominis",
                 CharacterRegion::Abdomen, restWorld,
                 CharacterBoneId::Pelvis, {0.08f, 0.99f, -0.01f},
                 CharacterBoneId::Spine, {0.052f, 1.24f, 0.078f},
                 0.016f, ProfileKind::Strap, 2, {0.03f, 0.0f, 0.025f});
    addBilateral(out, "gluteus_maximus", "Gluteus Maximus",
                 CharacterRegion::Pelvis, restWorld,
                 CharacterBoneId::Sacrum, {0.072f, 0.94f, -0.082f},
                 CharacterBoneId::LeftFemur, {0.108f, 0.865f, -0.03f},
                 0.055f, ProfileKind::Convergent, 0, {0.025f, 0.0f, -0.035f});
    addBilateral(out, "gluteus_medius", "Gluteus Medius",
                 CharacterRegion::Pelvis, restWorld,
                 CharacterBoneId::Pelvis, {0.115f, 1.00f, -0.032f},
                 CharacterBoneId::LeftFemur, {0.118f, 0.92f, -0.012f},
                 0.032f, ProfileKind::Convergent, 1, {0.02f, 0.0f, -0.015f});
    addBilateral(out, "gluteus_minimus", "Gluteus Minimus",
                 CharacterRegion::Pelvis, restWorld,
                 CharacterBoneId::Pelvis, {0.092f, 0.99f, -0.02f},
                 CharacterBoneId::LeftFemur, {0.107f, 0.93f, 0.0f},
                 0.022f, ProfileKind::Convergent, 2, {0.01f, 0.0f, -0.01f});
    addBilateral(out, "piriformis", "Piriformis",
                 CharacterRegion::Pelvis, restWorld,
                 CharacterBoneId::Sacrum, {0.045f, 0.945f, -0.070f},
                 CharacterBoneId::LeftFemur, {0.128f, 0.925f, -0.012f},
                 0.012f, ProfileKind::Convergent, 2, {0.0f, 0.0f, -0.01f},
                 0.22f);
    addBilateral(out, "obturator_internus", "Obturator Internus",
                 CharacterRegion::Pelvis, restWorld,
                 CharacterBoneId::Pelvis, {0.045f, 0.89f, -0.02f},
                 CharacterBoneId::LeftFemur, {0.126f, 0.925f, -0.015f},
                 0.011f, ProfileKind::Strap, 2, {0.0f, 0.0f, -0.01f},
                 0.20f);
    addBilateral(out, "obturator_externus", "Obturator Externus",
                 CharacterRegion::Pelvis, restWorld,
                 CharacterBoneId::Pelvis, {0.032f, 0.90f, 0.015f},
                 CharacterBoneId::LeftFemur, {0.102f, 0.915f, -0.010f},
                 0.010f, ProfileKind::Strap, 2, {0.0f, 0.0f, -0.01f},
                 0.20f);
    addBilateral(out, "quadratus_femoris", "Quadratus Femoris",
                 CharacterRegion::Pelvis, restWorld,
                 CharacterBoneId::Pelvis, {0.048f, 0.90f, -0.055f},
                 CharacterBoneId::LeftFemur, {0.112f, 0.91f, -0.025f},
                 0.013f, ProfileKind::Strap, 2, {0.0f, 0.0f, -0.01f},
                 0.20f);

    // ── Upper arm / forearm ─────────────────────────────────────────────
    addBilateral(out, "biceps_brachii", "Biceps Brachii (Distal Belly)",
                 CharacterRegion::LeftUpperArm, restWorld,
                 CharacterBoneId::LeftHumerus, {0.213f, 1.30f, 0.028f},
                 CharacterBoneId::LeftRadius, {0.222f, 1.195f, 0.018f},
                 0.020f, ProfileKind::Fusiform, 0, {0.015f, 0.0f, 0.02f});
    addBilateral(out, "brachialis", "Brachialis",
                 CharacterRegion::LeftUpperArm, restWorld,
                 CharacterBoneId::LeftHumerus, {0.212f, 1.32f, 0.006f},
                 CharacterBoneId::LeftUlna, {0.196f, 1.19f, 0.012f},
                 0.024f, ProfileKind::Fusiform, 1, {0.012f, 0.0f, 0.012f});
    addBilateral(out, "triceps_long_head", "Triceps Long Head",
                 CharacterRegion::LeftUpperArm, restWorld,
                 CharacterBoneId::LeftScapula, {0.16f, 1.46f, -0.05f},
                 CharacterBoneId::LeftUlna, {0.20f, 1.195f, -0.026f},
                 0.028f, ProfileKind::Fusiform, 0, {-0.008f, 0.0f, -0.02f});
    addBilateral(out, "triceps_lateral_head", "Triceps Lateral Head",
                 CharacterRegion::LeftUpperArm, restWorld,
                 CharacterBoneId::LeftHumerus, {0.232f, 1.36f, -0.018f},
                 CharacterBoneId::LeftUlna, {0.207f, 1.195f, -0.026f},
                 0.024f, ProfileKind::Fusiform, 0, {0.012f, 0.0f, -0.015f});
    addBilateral(out, "triceps_medial_head", "Triceps Medial Head",
                 CharacterRegion::LeftUpperArm, restWorld,
                 CharacterBoneId::LeftHumerus, {0.20f, 1.30f, -0.022f},
                 CharacterBoneId::LeftUlna, {0.20f, 1.195f, -0.026f},
                 0.018f, ProfileKind::Fusiform, 2, {0.0f, 0.0f, -0.012f});
    addBilateral(out, "anconeus", "Anconeus",
                 CharacterRegion::LeftUpperArm, restWorld,
                 CharacterBoneId::LeftHumerus, {0.224f, 1.215f, -0.018f},
                 CharacterBoneId::LeftUlna, {0.202f, 1.190f, -0.030f},
                 0.008f, ProfileKind::Fusiform, 2, {0.0f, 0.0f, -0.008f},
                 0.18f);
    addBilateral(out, "forearm_flexor_carpi_radialis",
                 "Forearm Flexor Carpi Radialis",
                 CharacterRegion::LeftForearm, restWorld,
                 CharacterBoneId::LeftHumerus, {0.188f, 1.19f, 0.012f},
                 CharacterBoneId::LeftMetacarpal2, {0.229f, 0.94f, 0.008f},
                 0.014f, ProfileKind::Strap, 0, {0.012f, 0.0f, 0.015f});
    addBilateral(out, "forearm_flexor_carpi_ulnaris",
                 "Forearm Flexor Carpi Ulnaris",
                 CharacterRegion::LeftForearm, restWorld,
                 CharacterBoneId::LeftHumerus, {0.188f, 1.19f, -0.01f},
                 CharacterBoneId::LeftCarpals, {0.195f, 0.945f, -0.006f},
                 0.013f, ProfileKind::Strap, 0, {0.012f, 0.0f, -0.01f});
    addBilateral(out, "forearm_flexor_digitorum_superficialis",
                 "Forearm Flexor Digitorum Superficialis",
                 CharacterRegion::LeftForearm, restWorld,
                 CharacterBoneId::LeftHumerus, {0.19f, 1.185f, 0.0f},
                 CharacterBoneId::LeftCarpals, {0.205f, 0.95f, 0.004f},
                 0.019f, ProfileKind::Strap, 1, {0.01f, 0.0f, 0.02f});
    addBilateral(out, "forearm_extensor_carpi_radialis",
                 "Forearm Extensor Carpi Radialis Deep Slip",
                 CharacterRegion::LeftForearm, restWorld,
                 CharacterBoneId::LeftHumerus, {0.228f, 1.19f, -0.006f},
                 CharacterBoneId::LeftMetacarpal3, {0.212f, 0.94f, 0.004f},
                 0.007f, ProfileKind::Strap, 2, {0.012f, 0.0f, -0.015f});
    addBilateral(out, "forearm_extensor_digitorum",
                 "Forearm Extensor Digitorum",
                 CharacterRegion::LeftForearm, restWorld,
                 CharacterBoneId::LeftHumerus, {0.228f, 1.19f, -0.016f},
                 CharacterBoneId::LeftCarpals, {0.205f, 0.955f, -0.014f},
                 0.016f, ProfileKind::Strap, 1, {0.01f, 0.0f, -0.02f});
    addBilateral(out, "forearm_extensor_carpi_ulnaris",
                 "Forearm Extensor Carpi Ulnaris",
                 CharacterRegion::LeftForearm, restWorld,
                 CharacterBoneId::LeftHumerus, {0.215f, 1.19f, -0.022f},
                 CharacterBoneId::LeftMetacarpal5, {0.178f, 0.942f, 0.0f},
                 0.012f, ProfileKind::Strap, 0, {0.015f, 0.0f, -0.012f});
    addBilateral(out, "brachioradialis", "Brachioradialis",
                 CharacterRegion::LeftForearm, restWorld,
                 CharacterBoneId::LeftHumerus, {0.228f, 1.30f, 0.012f},
                 CharacterBoneId::LeftRadius, {0.228f, 0.98f, 0.008f},
                 0.018f, ProfileKind::Fusiform, 0, {0.018f, 0.0f, 0.015f},
                 0.26f);

    // ── Thigh / leg ─────────────────────────────────────────────────────
    addBilateral(out, "tensor_fasciae_latae", "Tensor Fasciae Latae",
                 CharacterRegion::LeftThigh, restWorld,
                 CharacterBoneId::Pelvis, {0.11f, 0.985f, 0.042f},
                 CharacterBoneId::LeftTibia, {0.108f, 0.53f, 0.018f},
                 0.020f, ProfileKind::Strap, 0, {0.035f, 0.0f, 0.02f}, 0.24f);
    addBilateral(out, "rectus_femoris", "Rectus Femoris",
                 CharacterRegion::LeftThigh, restWorld,
                 CharacterBoneId::Pelvis, {0.075f, 0.975f, 0.038f},
                 CharacterBoneId::LeftPatella, {0.09f, 0.51f, 0.05f},
                 0.033f, ProfileKind::Fusiform, 0, {0.012f, 0.0f, 0.025f},
                 0.28f);
    addBilateral(out, "vastus_lateralis", "Vastus Lateralis",
                 CharacterRegion::LeftThigh, restWorld,
                 CharacterBoneId::LeftFemur, {0.126f, 0.80f, 0.0f},
                 CharacterBoneId::LeftPatella, {0.10f, 0.512f, 0.046f},
                 0.037f, ProfileKind::Convergent, 0, {0.022f, 0.0f, 0.015f});
    addBilateral(out, "vastus_medialis", "Vastus Medialis",
                 CharacterRegion::LeftThigh, restWorld,
                 CharacterBoneId::LeftFemur, {0.056f, 0.76f, 0.006f},
                 CharacterBoneId::LeftPatella, {0.08f, 0.51f, 0.05f},
                 0.034f, ProfileKind::Convergent, 0, {-0.012f, 0.0f, 0.025f});
    addBilateral(out, "vastus_intermedius", "Vastus Intermedius",
                 CharacterRegion::LeftThigh, restWorld,
                 CharacterBoneId::LeftFemur, {0.09f, 0.79f, 0.026f},
                 CharacterBoneId::LeftPatella, {0.09f, 0.512f, 0.055f},
                 0.026f, ProfileKind::Convergent, 2, {0.0f, 0.0f, 0.018f});
    addBilateral(out, "biceps_femoris", "Biceps Femoris",
                 CharacterRegion::LeftThigh, restWorld,
                 CharacterBoneId::Pelvis, {0.055f, 0.92f, -0.05f},
                 CharacterBoneId::LeftFibula, {0.114f, 0.478f, -0.008f},
                 0.032f, ProfileKind::Fusiform, 0, {-0.012f, 0.0f, -0.03f},
                 0.28f);
    addBilateral(out, "semitendinosus", "Semitendinosus",
                 CharacterRegion::LeftThigh, restWorld,
                 CharacterBoneId::Pelvis, {0.05f, 0.92f, -0.055f},
                 CharacterBoneId::LeftTibia, {0.08f, 0.482f, -0.01f},
                 0.026f, ProfileKind::Fusiform, 0, {-0.008f, 0.0f, -0.028f},
                 0.30f);
    addBilateral(out, "semimembranosus", "Semimembranosus",
                 CharacterRegion::LeftThigh, restWorld,
                 CharacterBoneId::Pelvis, {0.06f, 0.92f, -0.06f},
                 CharacterBoneId::LeftTibia, {0.078f, 0.492f, -0.02f},
                 0.028f, ProfileKind::Fusiform, 1, {-0.008f, 0.0f, -0.025f},
                 0.30f);
    addBilateral(out, "adductor_longus", "Adductor Longus",
                 CharacterRegion::LeftThigh, restWorld,
                 CharacterBoneId::Pelvis, {0.025f, 0.93f, 0.022f},
                 CharacterBoneId::LeftFemur, {0.07f, 0.78f, -0.004f},
                 0.024f, ProfileKind::Convergent, 0, {0.01f, 0.0f, 0.018f});
    addBilateral(out, "adductor_magnus", "Adductor Magnus",
                 CharacterRegion::LeftThigh, restWorld,
                 CharacterBoneId::Pelvis, {0.045f, 0.92f, -0.03f},
                 CharacterBoneId::LeftFemur, {0.076f, 0.60f, -0.01f},
                 0.034f, ProfileKind::Convergent, 1, {0.015f, 0.0f, 0.012f});
    addBilateral(out, "adductor_brevis", "Adductor Brevis",
                 CharacterRegion::LeftThigh, restWorld,
                 CharacterBoneId::Pelvis, {0.03f, 0.93f, 0.0f},
                 CharacterBoneId::LeftFemur, {0.075f, 0.79f, 0.0f},
                 0.018f, ProfileKind::Convergent, 2, {0.008f, 0.0f, 0.012f});
    addBilateral(out, "sartorius", "Sartorius",
                 CharacterRegion::LeftThigh, restWorld,
                 CharacterBoneId::Pelvis, {0.105f, 0.98f, 0.035f},
                 CharacterBoneId::LeftTibia, {0.07f, 0.482f, 0.01f},
                 0.014f, ProfileKind::LongStrap, 0, {0.032f, 0.0f, 0.03f},
                 0.26f);
    addBilateral(out, "gracilis", "Gracilis",
                 CharacterRegion::LeftThigh, restWorld,
                 CharacterBoneId::Pelvis, {0.035f, 0.93f, 0.012f},
                 CharacterBoneId::LeftTibia, {0.065f, 0.482f, 0.015f},
                 0.014f, ProfileKind::LongStrap, 1, {0.018f, 0.0f, 0.02f},
                 0.26f);
    addBilateral(out, "tibialis_anterior", "Tibialis Anterior",
                 CharacterRegion::LeftLowerLeg, restWorld,
                 CharacterBoneId::LeftTibia, {0.102f, 0.45f, 0.022f},
                 CharacterBoneId::LeftMetatarsal1, {0.076f, 0.046f, 0.018f},
                 0.018f, ProfileKind::Fusiform, 0, {0.012f, 0.0f, 0.018f});
    addBilateral(out, "tibialis_posterior", "Tibialis Posterior",
                 CharacterRegion::LeftLowerLeg, restWorld,
                 CharacterBoneId::LeftTibia, {0.096f, 0.44f, -0.026f},
                 CharacterBoneId::LeftTarsals, {0.086f, 0.062f, -0.012f},
                 0.016f, ProfileKind::Fusiform, 2, {0.0f, 0.0f, -0.018f});
    addBilateral(out, "gastrocnemius_medialis", "Gastrocnemius Medialis",
                 CharacterRegion::LeftLowerLeg, restWorld,
                 CharacterBoneId::LeftFemur, {0.066f, 0.512f, -0.028f},
                 CharacterBoneId::LeftTarsals, {0.09f, 0.056f, -0.055f},
                 0.029f, ProfileKind::Fusiform, 0, {-0.025f, 0.0f, -0.04f},
                 0.28f);
    addBilateral(out, "gastrocnemius_lateralis", "Gastrocnemius Lateralis",
                 CharacterRegion::LeftLowerLeg, restWorld,
                 CharacterBoneId::LeftFemur, {0.115f, 0.512f, -0.028f},
                 CharacterBoneId::LeftTarsals, {0.098f, 0.056f, -0.055f},
                 0.026f, ProfileKind::Fusiform, 0, {0.025f, 0.0f, -0.04f},
                 0.28f);
    addBilateral(out, "soleus", "Soleus",
                 CharacterRegion::LeftLowerLeg, restWorld,
                 CharacterBoneId::LeftTibia, {0.095f, 0.35f, -0.032f},
                 CharacterBoneId::LeftTarsals, {0.09f, 0.054f, -0.055f},
                 0.027f, ProfileKind::Pennate, 1, {0.0f, 0.0f, -0.025f},
                 0.28f, 15.0f);
    addBilateral(out, "peroneus_longus", "Peroneus Longus",
                 CharacterRegion::LeftLowerLeg, restWorld,
                 CharacterBoneId::LeftFibula, {0.122f, 0.45f, -0.004f},
                 CharacterBoneId::LeftMetatarsal1, {0.072f, 0.046f, 0.014f},
                 0.014f, ProfileKind::Strap, 0, {0.022f, 0.0f, 0.02f}, 0.26f);
    addBilateral(out, "peroneus_brevis", "Peroneus Brevis",
                 CharacterRegion::LeftLowerLeg, restWorld,
                 CharacterBoneId::LeftFibula, {0.12f, 0.37f, -0.006f},
                 CharacterBoneId::LeftMetatarsal5, {0.121f, 0.04f, -0.002f},
                 0.012f, ProfileKind::Strap, 1, {0.018f, 0.0f, 0.012f});

    // ── Additional shoulder / rotator cuff / arm structures ────────────
    addBilateral(out, "biceps_long_head", "Biceps Brachii Long Head",
                 CharacterRegion::LeftUpperArm, restWorld,
                 CharacterBoneId::LeftScapula, {0.176f, 1.492f, -0.004f},
                 CharacterBoneId::LeftRadius, {0.222f, 1.195f, 0.018f},
                 0.017f, ProfileKind::Fusiform, 1, {0.012f, 0.0f, 0.016f});
    addBilateral(out, "biceps_short_head", "Biceps Brachii Short Head",
                 CharacterRegion::LeftUpperArm, restWorld,
                 CharacterBoneId::LeftScapula, {0.166f, 1.486f, 0.026f},
                 CharacterBoneId::LeftRadius, {0.220f, 1.195f, 0.016f},
                 0.016f, ProfileKind::Fusiform, 1, {0.006f, 0.0f, 0.018f});
    addBilateral(out, "coracobrachialis", "Coracobrachialis",
                 CharacterRegion::LeftUpperArm, restWorld,
                 CharacterBoneId::LeftScapula, {0.165f, 1.482f, 0.030f},
                 CharacterBoneId::LeftHumerus, {0.214f, 1.315f, 0.006f},
                 0.013f, ProfileKind::Fusiform, 2, {0.008f, 0.0f, 0.012f});
    addBilateral(out, "teres_major", "Teres Major",
                 CharacterRegion::LeftUpperArm, restWorld,
                 CharacterBoneId::LeftScapula, {0.132f, 1.402f, -0.074f},
                 CharacterBoneId::LeftHumerus, {0.204f, 1.432f, 0.002f},
                 0.021f, ProfileKind::Convergent, 1, {0.0f, 0.012f, -0.016f});
    addBilateral(out, "teres_minor", "Teres Minor",
                 CharacterRegion::LeftUpperArm, restWorld,
                 CharacterBoneId::LeftScapula, {0.140f, 1.452f, -0.078f},
                 CharacterBoneId::LeftHumerus, {0.205f, 1.458f, -0.010f},
                 0.013f, ProfileKind::Convergent, 2, {0.0f, 0.006f, -0.010f});
    addBilateral(out, "infraspinatus", "Infraspinatus",
                 CharacterRegion::Thorax, restWorld,
                 CharacterBoneId::LeftScapula, {0.122f, 1.438f, -0.086f},
                 CharacterBoneId::LeftHumerus, {0.200f, 1.462f, -0.008f},
                 0.021f, ProfileKind::Convergent, 2, {0.0f, 0.008f, -0.014f});
    addBilateral(out, "supraspinatus", "Supraspinatus",
                 CharacterRegion::Thorax, restWorld,
                 CharacterBoneId::LeftScapula, {0.102f, 1.482f, -0.060f},
                 CharacterBoneId::LeftHumerus, {0.190f, 1.472f, 0.000f},
                 0.015f, ProfileKind::Convergent, 2, {0.0f, 0.008f, -0.010f});
    addBilateral(out, "subscapularis", "Subscapularis",
                 CharacterRegion::Thorax, restWorld,
                 CharacterBoneId::LeftScapula, {0.122f, 1.438f, -0.056f},
                 CharacterBoneId::LeftHumerus, {0.195f, 1.462f, 0.010f},
                 0.021f, ProfileKind::Convergent, 2, {0.0f, 0.008f, 0.012f});
    addBilateral(out, "rhomboid_major", "Rhomboid Major",
                 CharacterRegion::Thorax, restWorld,
                 CharacterBoneId::Thoracic3, {0.024f, 1.448f, -0.078f},
                 CharacterBoneId::LeftScapula, {0.112f, 1.428f, -0.090f},
                 0.015f, ProfileKind::Strap, 2, {0.0f, 0.004f, -0.010f});
    addBilateral(out, "rhomboid_minor", "Rhomboid Minor",
                 CharacterRegion::Thorax, restWorld,
                 CharacterBoneId::Cervical3, {0.018f, 1.552f, -0.058f},
                 CharacterBoneId::LeftScapula, {0.108f, 1.468f, -0.084f},
                 0.009f, ProfileKind::Strap, 2, {0.0f, 0.004f, -0.008f});
    addBilateral(out, "multifidus", "Multifidus",
                 CharacterRegion::Abdomen, restWorld,
                 CharacterBoneId::Sacrum, {0.026f, 0.938f, -0.056f},
                 CharacterBoneId::Thoracic2, {0.020f, 1.380f, -0.064f},
                 0.013f, ProfileKind::Strap, 2, {0.0f, 0.0f, -0.010f});
    addBilateral(out, "quadratus_lumborum", "Quadratus Lumborum",
                 CharacterRegion::Abdomen, restWorld,
                 CharacterBoneId::Pelvis, {0.060f, 0.955f, -0.035f},
                 CharacterBoneId::LeftRibsLower, {0.040f, 1.19f, -0.06f},
                 0.020f, ProfileKind::Strap, 2, {0.0f, 0.0f, -0.01f},
                 0.22f);
    addBilateral(out, "pectoralis_major_clavicular",
                 "Pectoralis Major Clavicular Head",
                 CharacterRegion::Thorax, restWorld,
                 CharacterBoneId::LeftClavicle, {0.070f, 1.500f, 0.048f},
                 CharacterBoneId::LeftHumerus, {0.186f, 1.450f, 0.030f},
                 0.026f, ProfileKind::Convergent, 0, {0.0f, 0.018f, 0.016f});
    addBilateral(out, "pectoralis_major_sternocostal",
                 "Pectoralis Major Sternocostal Head",
                 CharacterRegion::Thorax, restWorld,
                 CharacterBoneId::Sternum, {0.024f, 1.420f, 0.105f},
                 CharacterBoneId::LeftHumerus, {0.188f, 1.432f, 0.029f},
                 0.034f, ProfileKind::Convergent, 0, {0.0f, 0.022f, 0.020f});
    addBilateral(out, "pectoralis_major_abdominal",
                 "Pectoralis Major Abdominal Head",
                 CharacterRegion::Thorax, restWorld,
                 CharacterBoneId::LeftRibsLower, {0.045f, 1.300f, 0.085f},
                 CharacterBoneId::LeftHumerus, {0.188f, 1.420f, 0.028f},
                 0.024f, ProfileKind::Convergent, 1, {0.0f, 0.018f, 0.018f});

    // ── Additional forearm musculature ─────────────────────────────────
    addBilateral(out, "pronator_teres", "Pronator Teres",
                 CharacterRegion::LeftForearm, restWorld,
                 CharacterBoneId::LeftHumerus, {0.188f, 1.198f, 0.012f},
                 CharacterBoneId::LeftRadius, {0.226f, 1.095f, 0.010f},
                 0.013f, ProfileKind::Fusiform, 0, {0.006f, 0.0f, 0.016f});
    addBilateral(out, "palmaris_longus", "Palmaris Longus",
                 CharacterRegion::LeftForearm, restWorld,
                 CharacterBoneId::LeftHumerus, {0.190f, 1.192f, 0.014f},
                 CharacterBoneId::LeftCarpals, {0.205f, 0.950f, 0.014f},
                 0.0075f, ProfileKind::LongStrap, 1, {0.006f, 0.0f, 0.016f});
    addBilateral(out, "forearm_flexor_digitorum_profundus",
                 "Forearm Flexor Digitorum Profundus",
                 CharacterRegion::LeftForearm, restWorld,
                 CharacterBoneId::LeftUlna, {0.195f, 1.180f, 0.002f},
                 CharacterBoneId::LeftCarpals, {0.205f, 0.952f, 0.008f},
                 0.015f, ProfileKind::Strap, 2, {0.005f, 0.0f, 0.016f});
    addBilateral(out, "forearm_flexor_pollicis_longus",
                 "Forearm Flexor Pollicis Longus",
                 CharacterRegion::LeftForearm, restWorld,
                 CharacterBoneId::LeftRadius, {0.214f, 1.175f, 0.006f},
                 CharacterBoneId::LeftThumbDistal, {0.253f, 0.877f, 0.026f},
                 0.0095f, ProfileKind::Fusiform, 2, {0.010f, 0.0f, 0.024f});
    addBilateral(out, "forearm_extensor_carpi_radialis_longus",
                 "Forearm Extensor Carpi Radialis Longus",
                 CharacterRegion::LeftForearm, restWorld,
                 CharacterBoneId::LeftHumerus, {0.226f, 1.262f, -0.010f},
                 CharacterBoneId::LeftMetacarpal2, {0.229f, 0.940f, 0.004f},
                 0.012f, ProfileKind::Strap, 0, {0.008f, 0.0f, 0.014f});
    addBilateral(out, "forearm_extensor_carpi_radialis_brevis",
                 "Forearm Extensor Carpi Radialis Brevis",
                 CharacterRegion::LeftForearm, restWorld,
                 CharacterBoneId::LeftHumerus, {0.228f, 1.232f, -0.012f},
                 CharacterBoneId::LeftMetacarpal3, {0.212f, 0.940f, 0.004f},
                 0.010f, ProfileKind::Strap, 0, {0.008f, 0.0f, 0.014f});
    addBilateral(out, "forearm_extensor_digiti_minimi",
                 "Forearm Extensor Digiti Minimi",
                 CharacterRegion::LeftForearm, restWorld,
                 CharacterBoneId::LeftHumerus, {0.225f, 1.222f, -0.018f},
                 CharacterBoneId::LeftMetacarpal5, {0.178f, 0.942f, 0.0f},
                 0.0075f, ProfileKind::Strap, 1, {0.008f, 0.0f, 0.016f});
    addBilateral(out, "forearm_extensor_pollicis_longus",
                 "Forearm Extensor Pollicis Longus",
                 CharacterRegion::LeftForearm, restWorld,
                 CharacterBoneId::LeftUlna, {0.203f, 1.150f, -0.018f},
                 CharacterBoneId::LeftThumbDistal, {0.253f, 0.877f, 0.026f},
                 0.0085f, ProfileKind::Strap, 1, {0.006f, 0.0f, -0.012f});
    addBilateral(out, "forearm_extensor_pollicis_brevis",
                 "Forearm Extensor Pollicis Brevis",
                 CharacterRegion::LeftForearm, restWorld,
                 CharacterBoneId::LeftRadius, {0.222f, 1.160f, -0.016f},
                 CharacterBoneId::LeftThumbProximal,
                 {0.246f, 0.905f, 0.022f}, 0.0080f, ProfileKind::Strap, 1,
                 {0.005f, 0.0f, -0.010f});
    addBilateral(out, "supinator", "Supinator",
                 CharacterRegion::LeftForearm, restWorld,
                 CharacterBoneId::LeftHumerus, {0.200f, 1.202f, 0.000f},
                 CharacterBoneId::LeftRadius, {0.227f, 1.140f, 0.010f},
                 0.012f, ProfileKind::Convergent, 2, {0.006f, 0.0f, 0.012f});
    addBilateral(out, "pronator_quadratus", "Pronator Quadratus",
                 CharacterRegion::LeftForearm, restWorld,
                 CharacterBoneId::LeftUlna, {0.195f, 1.030f, 0.002f},
                 CharacterBoneId::LeftRadius, {0.218f, 1.030f, 0.006f},
                 0.009f, ProfileKind::Strap, 2, {0.004f, 0.0f, 0.010f});

    // ── Additional hip / thigh and lower-leg musculature ───────────────
    addBilateral(out, "iliopsoas", "Iliopsoas",
                 CharacterRegion::LeftThigh, restWorld,
                 CharacterBoneId::Lumbar3, {0.028f, 1.208f, 0.000f},
                 CharacterBoneId::LeftFemur, {0.094f, 0.900f, 0.010f},
                 0.021f, ProfileKind::Fusiform, 2, {0.024f, 0.0f, 0.020f});
    addBilateral(out, "pectineus", "Pectineus",
                 CharacterRegion::LeftThigh, restWorld,
                 CharacterBoneId::Pelvis, {0.034f, 0.930f, 0.030f},
                 CharacterBoneId::LeftFemur, {0.075f, 0.875f, 0.005f},
                 0.015f, ProfileKind::Convergent, 2, {0.008f, 0.0f, 0.016f});
    addBilateral(out, "extensor_digitorum_longus", "Extensor Digitorum Longus",
                 CharacterRegion::LeftLowerLeg, restWorld,
                 CharacterBoneId::LeftTibia, {0.104f, 0.456f, 0.020f},
                 CharacterBoneId::LeftMetatarsal3, {0.090f, 0.040f, 0.020f},
                 0.0135f, ProfileKind::Strap, 0, {0.012f, 0.0f, 0.016f});
    addBilateral(out, "extensor_hallucis_longus", "Extensor Hallucis Longus",
                 CharacterRegion::LeftLowerLeg, restWorld,
                 CharacterBoneId::LeftFibula, {0.112f, 0.430f, 0.012f},
                 CharacterBoneId::LeftHalluxDistal, {0.086f, 0.035f, 0.075f},
                 0.0095f, ProfileKind::Strap, 1, {0.010f, 0.0f, 0.016f});
    addBilateral(out, "flexor_digitorum_longus", "Flexor Digitorum Longus",
                 CharacterRegion::LeftLowerLeg, restWorld,
                 CharacterBoneId::LeftTibia, {0.092f, 0.440f, -0.020f},
                 CharacterBoneId::LeftToe5Distal, {0.090f, 0.030f, 0.100f},
                 0.0135f, ProfileKind::Strap, 2, {0.0f, 0.0f, -0.016f});
    addBilateral(out, "flexor_hallucis_longus", "Flexor Hallucis Longus",
                 CharacterRegion::LeftLowerLeg, restWorld,
                 CharacterBoneId::LeftFibula, {0.112f, 0.420f, -0.022f},
                 CharacterBoneId::LeftHalluxDistal, {0.086f, 0.035f, 0.072f},
                 0.0125f, ProfileKind::Fusiform, 2, {0.0f, 0.0f, -0.014f});

    // ── Intrinsic hands ────────────────────────────────────────────────

    // ── Breathing / diaphragm ──────────────────────────────────────────
    addMidline(out, "diaphragm", "Diaphragm", CharacterRegion::Thorax,
               restWorld, CharacterBoneId::Lumbar3, {0.0f, 1.21f, -0.02f},
               CharacterBoneId::Sternum, {0.0f, 1.40f, 0.092f}, 0.055f,
               ProfileKind::Convergent, 2, {0.0f, 0.06f, 0.03f}, 0.16f);

    // ── Facial muscles ─────────────────────────────────────────────────
    const float faceContraction = 0.24f;
    addBilateral(out, "frontalis", "Frontalis",
                 CharacterRegion::Face, restWorld,
                 CharacterBoneId::Skull, {0.0234f, 1.830f, 0.0745f},
                 CharacterBoneId::Skull, {0.0340f, 1.762f, 0.0936f},
                 0.009f, ProfileKind::Strap, 0, {0.0f, 0.0f, 0.008f},
                 faceContraction);
    addBilateral(out, "temporalis", "Temporalis",
                 CharacterRegion::Face, restWorld,
                 CharacterBoneId::Skull, {0.0723f, 1.808f, 0.0106f},
                 CharacterBoneId::Mandible, {0.0553f, 1.734f, 0.0425f},
                 0.018f, ProfileKind::Convergent, 1, {0.015f, 0.0f, 0.0f},
                 faceContraction);
    addBilateral(out, "orbicularis_oculi", "Orbicularis Oculi",
                 CharacterRegion::LeftEye, restWorld,
                 CharacterBoneId::Skull, {0.0170f, 1.753f, 0.0979f},
                 CharacterBoneId::Skull, {0.0170f, 1.7255f, 0.1000f},
                 0.006f, ProfileKind::Sphincter, 0, {0.0f, 0.012f, 0.006f},
                 faceContraction);
    addBilateral(out, "zygomaticus_major", "Zygomaticus Major",
                 CharacterRegion::Face, restWorld,
                 CharacterBoneId::Skull, {0.0532f, 1.753f, 0.0585f},
                 CharacterBoneId::Skull, {0.0255f, 1.669f, 0.0979f},
                 0.0065f, ProfileKind::Strap, 0, {0.008f, 0.0f, 0.012f},
                 faceContraction);
    addBilateral(out, "zygomaticus_minor", "Zygomaticus Minor",
                 CharacterRegion::Face, restWorld,
                 CharacterBoneId::Skull, {0.0447f, 1.760f, 0.0723f},
                 CharacterBoneId::Skull, {0.0213f, 1.685f, 0.1020f},
                 0.0055f, ProfileKind::Strap, 0, {0.006f, 0.0f, 0.01f},
                 faceContraction);
    addBilateral(out, "risorius", "Risorius",
                 CharacterRegion::Face, restWorld,
                 CharacterBoneId::Skull, {0.0585f, 1.723f, 0.0479f},
                 CharacterBoneId::Mandible, {0.0298f, 1.669f, 0.0979f},
                 0.0055f, ProfileKind::Strap, 0, {0.006f, 0.0f, 0.012f},
                 faceContraction);
    addBilateral(out, "buccinator", "Buccinator",
                 CharacterRegion::Face, restWorld,
                 CharacterBoneId::Skull, {0.0447f, 1.702f, 0.0532f},
                 CharacterBoneId::Mandible, {0.0277f, 1.670f, 0.0979f},
                 0.010f, ProfileKind::Convergent, 2, {0.008f, 0.0f, 0.02f},
                 faceContraction);
    addBilateral(out, "masseter", "Masseter",
                 CharacterRegion::Face, restWorld,
                 CharacterBoneId::Skull, {0.0638f, 1.757f, 0.0426f},
                 CharacterBoneId::Mandible, {0.0489f, 1.683f, 0.0213f},
                 0.015f, ProfileKind::Pennate, 0, {0.008f, 0.0f, 0.012f},
                 faceContraction, 8.0f);
    addBilateral(out, "orbicularis_oris", "Orbicularis Oris",
                 CharacterRegion::Mouth, restWorld,
                 CharacterBoneId::Mandible, {0.0266f, 1.670f, 0.0979f},
                 CharacterBoneId::Mandible, {0.0f, 1.677f, 0.1053f},
                 0.006f, ProfileKind::Sphincter, 0, {0.0f, 0.008f, 0.006f},
                 faceContraction);
    addBilateral(out, "mentalis", "Mentalis",
                 CharacterRegion::Face, restWorld,
                 CharacterBoneId::Mandible, {0.0117f, 1.657f, 0.0872f},
                 CharacterBoneId::Mandible, {0.0128f, 1.677f, 0.0979f},
                 0.006f, ProfileKind::Strap, 0, {0.0f, 0.0f, 0.008f},
                 faceContraction);
    addBilateral(out, "depressor_anguli_oris", "Depressor Anguli Oris",
                 CharacterRegion::Face, restWorld,
                 CharacterBoneId::Mandible, {0.0383f, 1.649f, 0.0830f},
                 CharacterBoneId::Mandible, {0.0298f, 1.669f, 0.0979f},
                 0.006f, ProfileKind::Strap, 0, {0.006f, 0.0f, 0.01f},
                 faceContraction);
    addBilateral(out, "nasalis", "Nasalis",
                 CharacterRegion::Nose, restWorld,
                 CharacterBoneId::Skull, {0.0106f, 1.711f, 0.0979f},
                 CharacterBoneId::Skull, {0.0149f, 1.736f, 0.1021f},
                 0.005f, ProfileKind::Strap, 0, {0.004f, 0.0f, 0.008f},
                 faceContraction);
    addBilateral(out, "sternocleidomastoid", "Sternocleidomastoid",
                 CharacterRegion::Neck, restWorld,
                 CharacterBoneId::Sternum, {0.030f, 1.44f, 0.075f},
                 CharacterBoneId::Skull, {0.060f, 1.70f, 0.010f},
                 0.014f, ProfileKind::Strap, 0, {0.0f, 0.0f, 0.01f},
                 0.20f);
    addBilateral(out, "platysma", "Platysma",
                 CharacterRegion::Neck, restWorld,
                 CharacterBoneId::LeftClavicle, {0.0532f, 1.543f, 0.0691f},
                 CharacterBoneId::Mandible, {0.0340f, 1.702f, 0.0766f},
                 0.008f, ProfileKind::Strap, 0, {0.01f, 0.0f, 0.015f},
                 faceContraction);

    addBilateral(out, "corrugator_supercilii", "Corrugator Supercilii",
                 CharacterRegion::Face, restWorld,
                 CharacterBoneId::Skull, {0.0106f, 1.7562f, 0.0679f},
                 CharacterBoneId::Skull, {0.0276f, 1.7530f, 0.0732f},
                 0.0048f, ProfileKind::Strap, 0,
                 {0.0f, 0.0f, 0.008f}, 0.24f, 0.0f);
    addMidline(out, "procerus", "Procerus",
                 CharacterRegion::Face, restWorld,
                 CharacterBoneId::Skull, {0.0000f, 1.7360f, 0.0679f},
                 CharacterBoneId::Skull, {0.0000f, 1.7594f, 0.0722f},
                 0.0045f, ProfileKind::Strap, 0, {0.0f, 0.0f, 0.006f},
                 0.22f);
    addBilateral(out, "levator_labii_superioris", "Levator Labii Superioris",
                 CharacterRegion::Face, restWorld,
                 CharacterBoneId::Skull, {0.0255f, 1.7212f, 0.0679f},
                 CharacterBoneId::Skull, {0.0138f, 1.6745f, 0.0806f},
                 0.0055f, ProfileKind::Strap, 0,
                 {0.0f, 0.0f, 0.008f}, 0.24f, 0.0f);
    addBilateral(out, "levator_labii_superioris_alaeque_nasi", "Levator Labii Superioris Alaeque Nasi",
                 CharacterRegion::Face, restWorld,
                 CharacterBoneId::Skull, {0.0149f, 1.7382f, 0.0679f},
                 CharacterBoneId::Skull, {0.0117f, 1.6851f, 0.0817f},
                 0.0048f, ProfileKind::Strap, 0,
                 {0.0f, 0.0f, 0.008f}, 0.24f, 0.0f);
    addBilateral(out, "levator_anguli_oris", "Levator Anguli Oris",
                 CharacterRegion::Face, restWorld,
                 CharacterBoneId::Skull, {0.0265f, 1.7021f, 0.0679f},
                 CharacterBoneId::Mandible, {0.0244f, 1.6649f, 0.0775f},
                 0.0052f, ProfileKind::Strap, 0,
                 {0.0f, 0.0f, 0.008f}, 0.24f, 0.0f);
    addBilateral(out, "depressor_labii_inferioris", "Depressor Labii Inferioris",
                 CharacterRegion::Face, restWorld,
                 CharacterBoneId::Mandible, {0.0212f, 1.6458f, 0.0552f},
                 CharacterBoneId::Mandible, {0.0149f, 1.6554f, 0.0806f},
                 0.0055f, ProfileKind::Strap, 0,
                 {0.0f, 0.0f, 0.008f}, 0.24f, 0.0f);



    // ── Task 11 comprehensive muscular inventory additions ─────────────
    addBilateral(out, "occipitalis", "Occipitalis", CharacterRegion::Face, restWorld,
                 CharacterBoneId::Skull, {0.0250f, 1.7350f, -0.0920f},
                 CharacterBoneId::Skull, {0.0280f, 1.8150f, -0.0500f},
                 0.0080f, ProfileKind::Strap, 0, {0.0f, 0.0f, 0.0f}, 0.22f, 0.0f);
    addBilateral(out, "pterygoideus_medialis", "Medial Pterygoid", CharacterRegion::Face, restWorld,
                 CharacterBoneId::Skull, {0.0450f, 1.7000f, 0.0100f},
                 CharacterBoneId::Mandible, {0.0450f, 1.6650f, -0.0150f},
                 0.0090f, ProfileKind::Pennate, 2, {0.0f, 0.0f, 0.0f}, 0.22f, 12.0f);
    addBilateral(out, "pterygoideus_lateralis", "Lateral Pterygoid", CharacterRegion::Face, restWorld,
                 CharacterBoneId::Skull, {0.0500f, 1.7200f, 0.0050f},
                 CharacterBoneId::Mandible, {0.0420f, 1.6850f, 0.0200f},
                 0.0080f, ProfileKind::Pennate, 2, {0.0f, 0.0f, 0.0f}, 0.20f, 10.0f);
    addBilateral(out, "scalenus_anterior", "Scalenus Anterior", CharacterRegion::Neck, restWorld,
                 CharacterBoneId::Cervical3, {0.0180f, 1.5550f, -0.0100f},
                 CharacterBoneId::LeftRib1, {0.0550f, 1.4700f, 0.0200f},
                 0.0070f, ProfileKind::Strap, 2, {0.0f, 0.0f, 0.0f}, 0.18f, 0.0f);
    addBilateral(out, "scalenus_medius", "Scalenus Medius", CharacterRegion::Neck, restWorld,
                 CharacterBoneId::Cervical3, {0.0200f, 1.5650f, -0.0250f},
                 CharacterBoneId::LeftRib1, {0.0720f, 1.4750f, -0.0050f},
                 0.0080f, ProfileKind::Strap, 2, {0.0f, 0.0f, 0.0f}, 0.18f, 0.0f);
    addBilateral(out, "scalenus_posterior", "Scalenus Posterior", CharacterRegion::Neck, restWorld,
                 CharacterBoneId::Cervical4, {0.0200f, 1.5350f, -0.0450f},
                 CharacterBoneId::LeftRib2, {0.0800f, 1.4550f, -0.0200f},
                 0.0060f, ProfileKind::Strap, 2, {0.0f, 0.0f, 0.0f}, 0.16f, 0.0f);
    addBilateral(out, "longus_capitis", "Longus Capitis", CharacterRegion::Neck, restWorld,
                 CharacterBoneId::Cervical4, {0.0180f, 1.5350f, -0.0080f},
                 CharacterBoneId::Skull, {0.0220f, 1.6550f, -0.0200f},
                 0.0070f, ProfileKind::Strap, 2, {0.0f, 0.0f, 0.0f}, 0.16f, 0.0f);
    addBilateral(out, "longus_colli", "Longus Colli", CharacterRegion::Neck, restWorld,
                 CharacterBoneId::Cervical5, {0.0180f, 1.4900f, -0.0100f},
                 CharacterBoneId::Thoracic2, {0.0220f, 1.3700f, -0.0350f},
                 0.0070f, ProfileKind::Strap, 2, {0.0f, 0.0f, 0.0f}, 0.16f, 0.0f);
    addBilateral(out, "splenius_capitis", "Splenius Capitis", CharacterRegion::Neck, restWorld,
                 CharacterBoneId::Cervical3, {0.0200f, 1.5450f, -0.0550f},
                 CharacterBoneId::Skull, {0.0450f, 1.6700f, -0.0700f},
                 0.0100f, ProfileKind::Convergent, 1, {0.0f, 0.0f, 0.0f}, 0.20f, 0.0f);
    addBilateral(out, "splenius_cervicis", "Splenius Cervicis", CharacterRegion::Neck, restWorld,
                 CharacterBoneId::Thoracic1, {0.0200f, 1.5000f, -0.0700f},
                 CharacterBoneId::Cervical3, {0.0250f, 1.5750f, -0.0550f},
                 0.0080f, ProfileKind::Convergent, 1, {0.0f, 0.0f, 0.0f}, 0.18f, 0.0f);
    addBilateral(out, "levator_scapulae", "Levator Scapulae", CharacterRegion::Neck, restWorld,
                 CharacterBoneId::Cervical2, {0.0220f, 1.5600f, -0.0400f},
                 CharacterBoneId::LeftScapula, {0.1150f, 1.4700f, -0.0750f},
                 0.0100f, ProfileKind::Convergent, 1, {0.0f, 0.0f, 0.0f}, 0.20f, 0.0f);
    addBilateral(out, "digastricus", "Digastric", CharacterRegion::Neck, restWorld,
                 CharacterBoneId::Skull, {0.0200f, 1.6350f, -0.0200f},
                 CharacterBoneId::Hyoid, {0.0180f, 1.5850f, 0.0350f},
                 0.0050f, ProfileKind::Strap, 2, {0.0f, 0.0f, 0.0f}, 0.18f, 0.0f);
    addBilateral(out, "mylohyoideus", "Mylohyoid", CharacterRegion::Neck, restWorld,
                 CharacterBoneId::Mandible, {0.0300f, 1.6200f, 0.0450f},
                 CharacterBoneId::Hyoid, {0.0150f, 1.5850f, 0.0450f},
                 0.0060f, ProfileKind::Convergent, 1, {0.0f, 0.0f, 0.0f}, 0.16f, 0.0f);
    addBilateral(out, "geniohyoideus", "Geniohyoid", CharacterRegion::Neck, restWorld,
                 CharacterBoneId::Mandible, {0.0100f, 1.6150f, 0.0650f},
                 CharacterBoneId::Hyoid, {0.0100f, 1.5820f, 0.0500f},
                 0.0050f, ProfileKind::Strap, 2, {0.0f, 0.0f, 0.0f}, 0.16f, 0.0f);
    addBilateral(out, "stylohyoideus", "Stylohyoid", CharacterRegion::Neck, restWorld,
                 CharacterBoneId::Skull, {0.0350f, 1.6350f, -0.0050f},
                 CharacterBoneId::Hyoid, {0.0220f, 1.5850f, 0.0300f},
                 0.0048f, ProfileKind::Strap, 2, {0.0f, 0.0f, 0.0f}, 0.16f, 0.0f);
    addBilateral(out, "sternohyoideus", "Sternohyoid", CharacterRegion::Neck, restWorld,
                 CharacterBoneId::Sternum, {0.0220f, 1.4800f, 0.0700f},
                 CharacterBoneId::Hyoid, {0.0180f, 1.5850f, 0.0450f},
                 0.0060f, ProfileKind::Strap, 0, {0.0f, 0.0f, 0.0f}, 0.16f, 0.0f);
    addBilateral(out, "omohyoideus", "Omohyoid", CharacterRegion::Neck, restWorld,
                 CharacterBoneId::LeftScapula, {0.1150f, 1.4700f, -0.0600f},
                 CharacterBoneId::Hyoid, {0.0200f, 1.5850f, 0.0400f},
                 0.0055f, ProfileKind::Strap, 1, {0.0f, 0.0f, 0.0f}, 0.16f, 0.0f);
    addBilateral(out, "sternothyroideus", "Sternothyroid", CharacterRegion::Neck, restWorld,
                 CharacterBoneId::Sternum, {0.0180f, 1.4600f, 0.0750f},
                 CharacterBoneId::Skull, {0.0180f, 1.5650f, 0.0500f},
                 0.0060f, ProfileKind::Strap, 1, {0.0f, 0.0f, 0.0f}, 0.16f, 0.0f);
    addBilateral(out, "thyrohyoideus", "Thyrohyoid", CharacterRegion::Neck, restWorld,
                 CharacterBoneId::Skull, {0.0180f, 1.5600f, 0.0500f},
                 CharacterBoneId::Hyoid, {0.0180f, 1.5880f, 0.0450f},
                 0.0045f, ProfileKind::Strap, 2, {0.0f, 0.0f, 0.0f}, 0.14f, 0.0f);
    addBilateral(out, "subclavius", "Subclavius", CharacterRegion::Thorax, restWorld,
                 CharacterBoneId::LeftRib1, {0.0400f, 1.4750f, 0.0350f},
                 CharacterBoneId::LeftClavicle, {0.0900f, 1.5050f, 0.0450f},
                 0.0070f, ProfileKind::Strap, 2, {0.0f, 0.0f, 0.0f}, 0.16f, 0.0f);
    addBilateral(out, "transversus_thoracis", "Transversus Thoracis", CharacterRegion::Thorax, restWorld,
                 CharacterBoneId::Sternum, {0.0180f, 1.3600f, 0.1000f},
                 CharacterBoneId::LeftRibsLower, {0.0850f, 1.3800f, 0.0300f},
                 0.0060f, ProfileKind::Convergent, 2, {0.0f, 0.0f, 0.0f}, 0.14f, 0.0f);
    addBilateral(out, "iliocostalis", "Iliocostalis", CharacterRegion::Thorax, restWorld,
                 CharacterBoneId::Sacrum, {0.0550f, 0.9600f, -0.0550f},
                 CharacterBoneId::LeftRibsUpper, {0.1050f, 1.3000f, -0.0200f},
                 0.0140f, ProfileKind::Strap, 2, {0.0f, 0.0f, 0.0f}, 0.20f, 0.0f);
    addBilateral(out, "longissimus", "Longissimus", CharacterRegion::Thorax, restWorld,
                 CharacterBoneId::Sacrum, {0.0420f, 0.9600f, -0.0620f},
                 CharacterBoneId::Thoracic3, {0.0450f, 1.4300f, -0.0700f},
                 0.0160f, ProfileKind::Strap, 2, {0.0f, 0.0f, 0.0f}, 0.22f, 0.0f);
    addBilateral(out, "spinalis", "Spinalis", CharacterRegion::Thorax, restWorld,
                 CharacterBoneId::Lumbar1, {0.0280f, 0.9800f, -0.0600f},
                 CharacterBoneId::Thoracic3, {0.0280f, 1.4300f, -0.0740f},
                 0.0110f, ProfileKind::Strap, 2, {0.0f, 0.0f, 0.0f}, 0.20f, 0.0f);
    addBilateral(out, "rotatores", "Rotatores", CharacterRegion::Thorax, restWorld,
                 CharacterBoneId::Thoracic3, {0.0180f, 1.3900f, -0.0640f},
                 CharacterBoneId::Thoracic2, {0.0180f, 1.4300f, -0.0620f},
                 0.0060f, ProfileKind::Strap, 2, {0.0f, 0.0f, 0.0f}, 0.14f, 0.0f);
    addBilateral(out, "serratus_posterior_superior", "Serratus Posterior Superior", CharacterRegion::Thorax, restWorld,
                 CharacterBoneId::Thoracic1, {0.0180f, 1.5000f, -0.0700f},
                 CharacterBoneId::LeftRibsUpper, {0.0950f, 1.4150f, -0.0200f},
                 0.0090f, ProfileKind::Convergent, 1, {0.0f, 0.0f, 0.0f}, 0.14f, 0.0f);
    addBilateral(out, "serratus_posterior_inferior", "Serratus Posterior Inferior", CharacterRegion::Thorax, restWorld,
                 CharacterBoneId::Thoracic3, {0.0250f, 1.3100f, -0.0680f},
                 CharacterBoneId::LeftRibsLower, {0.1000f, 1.2500f, 0.0100f},
                 0.0090f, ProfileKind::Convergent, 1, {0.0f, 0.0f, 0.0f}, 0.14f, 0.0f);
    addBilateral(out, "extensor_indicis", "Extensor Indicis", CharacterRegion::LeftForearm, restWorld,
                 CharacterBoneId::LeftUlna, {0.2020f, 1.1000f, -0.0200f},
                 CharacterBoneId::LeftIndexMiddle, {0.2290f, 0.9000f, 0.0060f},
                 0.0065f, ProfileKind::Strap, 2, {0.0f, 0.0f, 0.0f}, 0.18f, 0.0f);
    addBilateral(out, "abductor_pollicis_longus", "Abductor Pollicis Longus", CharacterRegion::LeftForearm, restWorld,
                 CharacterBoneId::LeftRadius, {0.2050f, 1.1400f, -0.0200f},
                 CharacterBoneId::LeftMetacarpal1, {0.2350f, 0.9450f, 0.0160f},
                 0.0075f, ProfileKind::Pennate, 1, {0.0f, 0.0f, 0.0f}, 0.18f, 10.0f);
    addBilateral(out, "abductor_pollicis_brevis", "Abductor Pollicis Brevis", CharacterRegion::LeftThumb, restWorld,
                 CharacterBoneId::LeftCarpals, {0.2100f, 0.9450f, 0.0140f},
                 CharacterBoneId::LeftThumbProximal, {0.2460f, 0.9050f, 0.0240f},
                 0.0070f, ProfileKind::Fusiform, 0, {0.0f, 0.0f, 0.0f}, 0.22f, 0.0f);
    addBilateral(out, "flexor_pollicis_brevis", "Flexor Pollicis Brevis", CharacterRegion::LeftThumb, restWorld,
                 CharacterBoneId::LeftMetacarpal1, {0.2220f, 0.9350f, 0.0120f},
                 CharacterBoneId::LeftThumbProximal, {0.2460f, 0.9050f, 0.0220f},
                 0.0065f, ProfileKind::Fusiform, 1, {0.0f, 0.0f, 0.0f}, 0.20f, 0.0f);
    addBilateral(out, "opponens_pollicis", "Opponens Pollicis", CharacterRegion::LeftThumb, restWorld,
                 CharacterBoneId::LeftMetacarpal1, {0.2120f, 0.9350f, 0.0080f},
                 CharacterBoneId::LeftMetacarpal1, {0.2300f, 0.9150f, 0.0060f},
                 0.0060f, ProfileKind::Strap, 2, {0.0f, 0.0f, 0.0f}, 0.18f, 0.0f);
    addBilateral(out, "adductor_pollicis", "Adductor Pollicis", CharacterRegion::LeftThumb, restWorld,
                 CharacterBoneId::LeftMetacarpal3, {0.2140f, 0.9280f, 0.0080f},
                 CharacterBoneId::LeftThumbProximal, {0.2440f, 0.9150f, 0.0140f},
                 0.0068f, ProfileKind::Convergent, 1, {0.0f, 0.0f, 0.0f}, 0.20f, 0.0f);
    addBilateral(out, "abductor_digiti_minimi", "Abductor Digiti Minimi (Hand)", CharacterRegion::LeftLittleFinger, restWorld,
                 CharacterBoneId::LeftMetacarpal5, {0.1840f, 0.9450f, 0.0100f},
                 CharacterBoneId::LeftLittleProximal, {0.1780f, 0.9020f, 0.0060f},
                 0.0065f, ProfileKind::Fusiform, 0, {0.0f, 0.0f, 0.0f}, 0.22f, 0.0f);
    addBilateral(out, "flexor_digiti_minimi_brevis", "Flexor Digiti Minimi Brevis (Hand)", CharacterRegion::LeftLittleFinger, restWorld,
                 CharacterBoneId::LeftMetacarpal5, {0.1860f, 0.9380f, 0.0160f},
                 CharacterBoneId::LeftLittleProximal, {0.1780f, 0.9020f, 0.0080f},
                 0.0055f, ProfileKind::Fusiform, 1, {0.0f, 0.0f, 0.0f}, 0.20f, 0.0f);
    addBilateral(out, "opponens_digiti_minimi", "Opponens Digiti Minimi", CharacterRegion::LeftLittleFinger, restWorld,
                 CharacterBoneId::LeftMetacarpal5, {0.1900f, 0.9400f, 0.0080f},
                 CharacterBoneId::LeftMetacarpal5, {0.1810f, 0.9150f, 0.0060f},
                 0.0055f, ProfileKind::Strap, 2, {0.0f, 0.0f, 0.0f}, 0.18f, 0.0f);
    addBilateral(out, "lumbrical_1", "First Lumbrical", CharacterRegion::LeftIndexFinger, restWorld,
                 CharacterBoneId::LeftMetacarpal2, {0.2280f, 0.9200f, 0.0120f},
                 CharacterBoneId::LeftIndexProximal, {0.2290f, 0.9000f, 0.0040f},
                 0.0042f, ProfileKind::Fusiform, 1, {0.0f, 0.0f, 0.0f}, 0.18f, 0.0f);
    addBilateral(out, "lumbrical_2", "Second Lumbrical", CharacterRegion::LeftMiddleFinger, restWorld,
                 CharacterBoneId::LeftMetacarpal3, {0.2120f, 0.9200f, 0.0120f},
                 CharacterBoneId::LeftMiddleProximal, {0.2120f, 0.9000f, 0.0040f},
                 0.0042f, ProfileKind::Fusiform, 1, {0.0f, 0.0f, 0.0f}, 0.18f, 0.0f);
    addBilateral(out, "lumbrical_3", "Third Lumbrical", CharacterRegion::LeftRingFinger, restWorld,
                 CharacterBoneId::LeftMetacarpal4, {0.1980f, 0.9200f, 0.0120f},
                 CharacterBoneId::LeftRingProximal, {0.1980f, 0.9000f, 0.0040f},
                 0.0040f, ProfileKind::Fusiform, 1, {0.0f, 0.0f, 0.0f}, 0.18f, 0.0f);
    addBilateral(out, "lumbrical_4", "Fourth Lumbrical", CharacterRegion::LeftLittleFinger, restWorld,
                 CharacterBoneId::LeftMetacarpal5, {0.1860f, 0.9220f, 0.0120f},
                 CharacterBoneId::LeftLittleProximal, {0.1780f, 0.9020f, 0.0040f},
                 0.0038f, ProfileKind::Fusiform, 1, {0.0f, 0.0f, 0.0f}, 0.18f, 0.0f);
    addBilateral(out, "dorsal_interossei_1", "First Dorsal Interosseous", CharacterRegion::LeftIndexFinger, restWorld,
                 CharacterBoneId::LeftMetacarpal2, {0.2320f, 0.9250f, 0.0060f},
                 CharacterBoneId::LeftIndexProximal, {0.2300f, 0.9000f, 0.0040f},
                 0.0048f, ProfileKind::Pennate, 1, {0.0f, 0.0f, 0.0f}, 0.18f, 12.0f);
    addBilateral(out, "dorsal_interossei_2", "Second Dorsal Interosseous", CharacterRegion::LeftMiddleFinger, restWorld,
                 CharacterBoneId::LeftMetacarpal3, {0.2140f, 0.9250f, 0.0060f},
                 CharacterBoneId::LeftMiddleProximal, {0.2120f, 0.9000f, 0.0040f},
                 0.0045f, ProfileKind::Pennate, 1, {0.0f, 0.0f, 0.0f}, 0.18f, 12.0f);
    addBilateral(out, "dorsal_interossei_3", "Third Dorsal Interosseous", CharacterRegion::LeftRingFinger, restWorld,
                 CharacterBoneId::LeftMetacarpal4, {0.2000f, 0.9250f, 0.0060f},
                 CharacterBoneId::LeftRingProximal, {0.1980f, 0.9000f, 0.0040f},
                 0.0045f, ProfileKind::Pennate, 1, {0.0f, 0.0f, 0.0f}, 0.18f, 12.0f);
    addBilateral(out, "dorsal_interossei_4", "Fourth Dorsal Interosseous", CharacterRegion::LeftLittleFinger, restWorld,
                 CharacterBoneId::LeftMetacarpal5, {0.1880f, 0.9280f, 0.0060f},
                 CharacterBoneId::LeftLittleProximal, {0.1780f, 0.9020f, 0.0040f},
                 0.0042f, ProfileKind::Pennate, 1, {0.0f, 0.0f, 0.0f}, 0.18f, 12.0f);
    addBilateral(out, "palmar_interossei_1", "First Palmar Interosseous", CharacterRegion::LeftIndexFinger, restWorld,
                 CharacterBoneId::LeftMetacarpal2, {0.2300f, 0.9250f, 0.0080f},
                 CharacterBoneId::LeftIndexProximal, {0.2290f, 0.9000f, 0.0060f},
                 0.0040f, ProfileKind::Pennate, 1, {0.0f, 0.0f, 0.0f}, 0.16f, 8.0f);
    addBilateral(out, "palmar_interossei_2", "Second Palmar Interosseous", CharacterRegion::LeftRingFinger, restWorld,
                 CharacterBoneId::LeftMetacarpal3, {0.2120f, 0.9250f, 0.0080f},
                 CharacterBoneId::LeftRingProximal, {0.1980f, 0.9000f, 0.0060f},
                 0.0040f, ProfileKind::Pennate, 1, {0.0f, 0.0f, 0.0f}, 0.16f, 8.0f);
    addBilateral(out, "palmar_interossei_3", "Third Palmar Interosseous", CharacterRegion::LeftLittleFinger, restWorld,
                 CharacterBoneId::LeftMetacarpal5, {0.1880f, 0.9250f, 0.0080f},
                 CharacterBoneId::LeftLittleProximal, {0.1780f, 0.9020f, 0.0060f},
                 0.0040f, ProfileKind::Pennate, 1, {0.0f, 0.0f, 0.0f}, 0.16f, 8.0f);
    addBilateral(out, "pyramidalis", "Pyramidalis", CharacterRegion::Abdomen, restWorld,
                 CharacterBoneId::LeftPubis, {0.0180f, 0.9450f, 0.0800f},
                 CharacterBoneId::Pelvis, {0.0100f, 1.0450f, 0.0880f},
                 0.0065f, ProfileKind::Strap, 0, {0.0f, 0.0f, 0.0f}, 0.18f, 0.0f);
    addBilateral(out, "psoas_major", "Psoas Major", CharacterRegion::LeftThigh, restWorld,
                 CharacterBoneId::Lumbar3, {0.0300f, 1.2000f, 0.0020f},
                 CharacterBoneId::LeftFemur, {0.0850f, 0.9000f, 0.0080f},
                 0.0160f, ProfileKind::Fusiform, 2, {0.0f, 0.0f, 0.0f}, 0.24f, 0.0f);
    addBilateral(out, "iliacus", "Iliacus", CharacterRegion::LeftThigh, restWorld,
                 CharacterBoneId::LeftIlium, {0.0550f, 0.9850f, 0.0200f},
                 CharacterBoneId::LeftFemur, {0.0850f, 0.9000f, 0.0120f},
                 0.0140f, ProfileKind::Convergent, 2, {0.0f, 0.0f, 0.0f}, 0.22f, 0.0f);
    const auto pelvicFloorLayout = CharacterPelvicGirdleLandmarks::build(
        CharacterSkeleton{}, CharacterAnatomyProfile::defaultHuman());
    const auto& pfl = pelvicFloorLayout.sides[0];
    const float invPel = 1.0f / CharacterSkeleton::statureScale();
    const auto pfd = [&](const glm::vec3& p) { return p * invPel; };
    const glm::vec3 coccyxMid = glm::vec3(
        restWorld[static_cast<size_t>(CharacterBoneId::Coccyx)][3]) +
        glm::vec3(0.0f, -0.010f * pelvicFloorLayout.scale,
                  -0.006f * pelvicFloorLayout.zD);
    const glm::vec3 sacrumLowerFloor =
        CharacterPelvicGirdleLandmarks::sacrumPoint(
            pelvicFloorLayout, 0.72f,
            0.10f * pelvicFloorLayout.sacrumAlarSpan,
            -0.010f * pelvicFloorLayout.scale);
    addBilateral(out, "puborectalis", "Puborectalis", CharacterRegion::Pelvis, restWorld,
                 CharacterBoneId::LeftPubis,
                 pfd(pfl.pubicBodyCenter + glm::vec3(0.0f, 0.002f * pelvicFloorLayout.base,
                                                     0.0f)),
                 CharacterBoneId::Coccyx,
                 pfd(coccyxMid),
                 0.0080f, ProfileKind::Strap, 2, {0.0f, 0.0f, 0.0f}, 0.20f, 0.0f);
    addBilateral(out, "pubococcygeus", "Pubococcygeus", CharacterRegion::Pelvis, restWorld,
                 CharacterBoneId::LeftPubis,
                 pfd(pfl.pubicBodyCenter + glm::vec3(0.0f, -0.003f * pelvicFloorLayout.base,
                                                     -0.002f * pelvicFloorLayout.zD)),
                 CharacterBoneId::Coccyx,
                 pfd(coccyxMid + glm::vec3(0.0f, 0.004f * pelvicFloorLayout.scale,
                                           -0.002f * pelvicFloorLayout.zD)),
                 0.0080f, ProfileKind::Strap, 2, {0.0f, 0.0f, 0.0f}, 0.20f, 0.0f);
    addBilateral(out, "iliococcygeus", "Iliococcygeus", CharacterRegion::Pelvis, restWorld,
                 CharacterBoneId::LeftIlium,
                 pfd(pfl.iliacFossa + glm::vec3(0.0f, -0.020f * pelvicFloorLayout.base,
                                                -0.010f * pelvicFloorLayout.zD)),
                 CharacterBoneId::Coccyx,
                 pfd(coccyxMid),
                 0.0090f, ProfileKind::Strap, 2, {0.0f, 0.0f, 0.0f}, 0.20f, 0.0f);
    addBilateral(out, "coccygeus", "Coccygeus", CharacterRegion::Pelvis, restWorld,
                 CharacterBoneId::LeftIschium, pfd(pfl.ischialSpine),
                 CharacterBoneId::Sacrum,
                 pfd(sacrumLowerFloor),
                 0.0070f, ProfileKind::Strap, 2, {0.0f, 0.0f, 0.0f}, 0.18f, 0.0f);
    addBilateral(out, "gemellus_superior", "Superior Gemellus", CharacterRegion::Pelvis, restWorld,
                 CharacterBoneId::LeftIschium, {0.0450f, 0.9150f, -0.0480f},
                 CharacterBoneId::LeftFemur, {0.1240f, 0.9280f, -0.0170f},
                 0.0055f, ProfileKind::Strap, 2, {0.0f, 0.0f, 0.0f}, 0.16f, 0.0f);
    addBilateral(out, "gemellus_inferior", "Inferior Gemellus", CharacterRegion::Pelvis, restWorld,
                 CharacterBoneId::LeftIschium, {0.0480f, 0.8980f, -0.0520f},
                 CharacterBoneId::LeftFemur, {0.1260f, 0.9220f, -0.0160f},
                 0.0055f, ProfileKind::Strap, 2, {0.0f, 0.0f, 0.0f}, 0.16f, 0.0f);
    addBilateral(out, "biceps_femoris_long_head", "Biceps Femoris Long Head", CharacterRegion::LeftThigh, restWorld,
                 CharacterBoneId::LeftIschium, {0.0500f, 0.9250f, -0.0550f},
                 CharacterBoneId::LeftFibula, {0.1100f, 0.4800f, -0.0060f},
                 0.0240f, ProfileKind::Fusiform, 1, {0.0f, 0.0f, 0.0f}, 0.28f, 0.0f);
    addBilateral(out, "biceps_femoris_short_head", "Biceps Femoris Short Head", CharacterRegion::LeftThigh, restWorld,
                 CharacterBoneId::LeftFemur, {0.0950f, 0.8000f, -0.0450f},
                 CharacterBoneId::LeftFibula, {0.1100f, 0.4800f, -0.0060f},
                 0.0180f, ProfileKind::Fusiform, 2, {0.0f, 0.0f, 0.0f}, 0.26f, 0.0f);
    addBilateral(out, "popliteus", "Popliteus", CharacterRegion::LeftLowerLeg, restWorld,
                 CharacterBoneId::LeftFemur, {0.0850f, 0.5050f, -0.0200f},
                 CharacterBoneId::LeftTibia, {0.0900f, 0.4300f, -0.0250f},
                 0.0120f, ProfileKind::Convergent, 2, {0.0f, 0.0f, 0.0f}, 0.18f, 0.0f);
    addBilateral(out, "articularis_genus", "Articularis Genus", CharacterRegion::LeftThigh, restWorld,
                 CharacterBoneId::LeftFemur, {0.0880f, 0.7000f, 0.0320f},
                 CharacterBoneId::LeftPatella, {0.0900f, 0.5350f, 0.0520f},
                 0.0080f, ProfileKind::Strap, 2, {0.0f, 0.0f, 0.0f}, 0.14f, 0.0f);
    addBilateral(out, "plantaris", "Plantaris", CharacterRegion::LeftLowerLeg, restWorld,
                 CharacterBoneId::LeftFemur, {0.1000f, 0.5050f, -0.0300f},
                 CharacterBoneId::LeftTarsals, {0.0900f, 0.0560f, -0.0560f},
                 0.0055f, ProfileKind::Fusiform, 1, {0.0f, 0.0f, 0.0f}, 0.18f, 0.0f);
    addBilateral(out, "extensor_digitorum_brevis", "Extensor Digitorum Brevis", CharacterRegion::LeftFoot, restWorld,
                 CharacterBoneId::LeftCalcaneus, {0.0980f, 0.0600f, -0.0150f},
                 CharacterBoneId::LeftToe3Middle, {0.0980f, 0.0350f, 0.0750f},
                 0.0065f, ProfileKind::Strap, 0, {0.0f, 0.0f, 0.0f}, 0.16f, 0.0f);
    addBilateral(out, "extensor_hallucis_brevis", "Extensor Hallucis Brevis", CharacterRegion::LeftFoot, restWorld,
                 CharacterBoneId::LeftCalcaneus, {0.0820f, 0.0620f, -0.0120f},
                 CharacterBoneId::LeftHalluxProximal, {0.0860f, 0.0350f, 0.0750f},
                 0.0060f, ProfileKind::Strap, 0, {0.0f, 0.0f, 0.0f}, 0.16f, 0.0f);
    addBilateral(out, "abductor_hallucis", "Abductor Hallucis", CharacterRegion::LeftFoot, restWorld,
                 CharacterBoneId::LeftCalcaneus, {0.0750f, 0.0340f, -0.0300f},
                 CharacterBoneId::LeftHalluxProximal, {0.0800f, 0.0300f, 0.0700f},
                 0.0085f, ProfileKind::Fusiform, 0, {0.0f, 0.0f, 0.0f}, 0.18f, 0.0f);
    addBilateral(out, "flexor_digitorum_brevis", "Flexor Digitorum Brevis", CharacterRegion::LeftFoot, restWorld,
                 CharacterBoneId::LeftCalcaneus, {0.0900f, 0.0320f, -0.0340f},
                 CharacterBoneId::LeftToe3Middle, {0.0980f, 0.0280f, 0.0750f},
                 0.0080f, ProfileKind::Fusiform, 1, {0.0f, 0.0f, 0.0f}, 0.18f, 0.0f);
    addBilateral(out, "abductor_digiti_minimi_pedis", "Abductor Digiti Minimi (Foot)", CharacterRegion::LeftFoot, restWorld,
                 CharacterBoneId::LeftCalcaneus, {0.1100f, 0.0340f, -0.0260f},
                 CharacterBoneId::LeftToe5Proximal, {0.1180f, 0.0300f, 0.0680f},
                 0.0075f, ProfileKind::Fusiform, 0, {0.0f, 0.0f, 0.0f}, 0.18f, 0.0f);
    addBilateral(out, "quadratus_plantae", "Quadratus Plantae", CharacterRegion::LeftFoot, restWorld,
                 CharacterBoneId::LeftCalcaneus, {0.0950f, 0.0320f, -0.0320f},
                 CharacterBoneId::LeftToe5Middle, {0.1080f, 0.0260f, 0.0680f},
                 0.0070f, ProfileKind::Convergent, 2, {0.0f, 0.0f, 0.0f}, 0.16f, 0.0f);
    addBilateral(out, "lumbricals_pedis", "Lumbricals (Foot)", CharacterRegion::LeftFoot, restWorld,
                 CharacterBoneId::LeftToe3Proximal, {0.0950f, 0.0300f, 0.0450f},
                 CharacterBoneId::LeftToe3Middle, {0.0980f, 0.0280f, 0.0720f},
                 0.0045f, ProfileKind::Fusiform, 1, {0.0f, 0.0f, 0.0f}, 0.16f, 0.0f);
    addBilateral(out, "flexor_hallucis_brevis", "Flexor Hallucis Brevis", CharacterRegion::LeftFoot, restWorld,
                 CharacterBoneId::LeftCalcaneus, {0.0840f, 0.0320f, -0.0200f},
                 CharacterBoneId::LeftHalluxProximal, {0.0840f, 0.0300f, 0.0700f},
                 0.0070f, ProfileKind::Fusiform, 1, {0.0f, 0.0f, 0.0f}, 0.18f, 0.0f);
    addBilateral(out, "adductor_hallucis", "Adductor Hallucis", CharacterRegion::LeftFoot, restWorld,
                 CharacterBoneId::LeftCalcaneus, {0.0960f, 0.0300f, -0.0180f},
                 CharacterBoneId::LeftHalluxProximal, {0.0880f, 0.0300f, 0.0700f},
                 0.0068f, ProfileKind::Convergent, 2, {0.0f, 0.0f, 0.0f}, 0.16f, 0.0f);
    addBilateral(out, "flexor_digiti_minimi_brevis_pedis", "Flexor Digiti Minimi Brevis (Foot)", CharacterRegion::LeftFoot, restWorld,
                 CharacterBoneId::LeftMetatarsal5, {0.1100f, 0.0320f, 0.0300f},
                 CharacterBoneId::LeftToe5Proximal, {0.1180f, 0.0300f, 0.0680f},
                 0.0062f, ProfileKind::Fusiform, 1, {0.0f, 0.0f, 0.0f}, 0.16f, 0.0f);
    addBilateral(out, "plantar_interossei", "Plantar Interossei", CharacterRegion::LeftFoot, restWorld,
                 CharacterBoneId::LeftToe3Proximal, {0.0900f, 0.0280f, 0.0500f},
                 CharacterBoneId::LeftToe3Middle, {0.0940f, 0.0260f, 0.0740f},
                 0.0060f, ProfileKind::Pennate, 2, {0.0f, 0.0f, 0.0f}, 0.14f, 10.0f);
    addBilateral(out, "dorsal_interossei_pedis", "Dorsal Interossei (Foot)", CharacterRegion::LeftFoot, restWorld,
                 CharacterBoneId::LeftToe3Proximal, {0.1000f, 0.0320f, 0.0500f},
                 CharacterBoneId::LeftToe3Middle, {0.1020f, 0.0280f, 0.0740f},
                 0.0060f, ProfileKind::Pennate, 1, {0.0f, 0.0f, 0.0f}, 0.14f, 12.0f);
    refineShoulderGirdleAttachments(out, restWorld,
        CharacterShoulderGirdleLandmarks::build(
            skeleton, CharacterAnatomyProfile::defaultHuman()));
    refineUpperLimbAttachments(out, restWorld,
        CharacterUpperLimbLandmarks::build(
            skeleton, CharacterAnatomyProfile::defaultHuman()));
    refineLowerLimbAttachments(out, restWorld,
        CharacterLowerLimbLandmarks::build(
            skeleton, CharacterAnatomyProfile::defaultHuman()));
    return out;
}

const MuscleDefinition* MuscleCatalogue::find(
    const std::vector<MuscleDefinition>& muscles, const char* id) {
    if (!id) return nullptr;
    for (const MuscleDefinition& m : muscles) {
        if (m.id == id) return &m;
    }
    return nullptr;
}

bool MuscleCatalogue::validate(const std::vector<MuscleDefinition>& muscles,
                               std::string* error) {
    if (muscles.empty()) {
        if (error) *error = "muscle catalogue is empty";
        return false;
    }
    std::vector<std::string> bases;
    bases.reserve(muscles.size());
    for (const MuscleDefinition& muscle : muscles)
        bases.push_back(muscleBaseId(muscle.id));
    for (size_t i = 0; i < muscles.size(); ++i) {
        if (!muscles[i].valid()) {
            if (error) *error = "invalid muscle definition at index " +
                                std::to_string(i) + ": " + muscles[i].id;
            return false;
        }
        for (size_t j = i + 1; j < muscles.size(); ++j) {
            if (muscles[i].id == muscles[j].id) {
                if (error) *error = "duplicate muscle id " + muscles[i].id;
                return false;
            }
        }
        for (const std::string& neighbor : muscles[i].neighboringMuscles) {
            const std::string neighborBase = muscleBaseId(
                neighbor.rfind("muscle.", 0) == 0
                    ? neighbor : std::string("muscle.") + neighbor + ".left");
            if (std::find(bases.begin(), bases.end(), neighborBase) ==
                bases.end()) {
                if (error) *error = "unknown neighbouring muscle '" + neighbor +
                                    "' referenced by " + muscles[i].id;
                return false;
            }
        }
    }
    return true;
}
