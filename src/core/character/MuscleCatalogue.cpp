#include "src/core/character/MuscleCatalogue.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_inverse.hpp>

#include "src/core/character/CharacterSkeleton.hpp"

namespace {

enum class ProfileKind { Fusiform, Strap, Convergent, Pennate, Sphincter, LongStrap };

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

std::vector<glm::vec3> makePath(const glm::vec3& origin,
                                const glm::vec3& insertion,
                                const glm::vec3& bow) {
    std::vector<glm::vec3> path;
    path.reserve(5);
    for (int i = 0; i < 5; ++i) {
        const float t = static_cast<float>(i) / 4.0f;
        glm::vec3 p = glm::mix(origin, insertion, t);
        p += bow * std::sin(glm::pi<float>() * t);
        path.push_back(p);
    }
    return path;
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
    def.originLocal = toBoneLocal(restWorld, originBone, originWorld);
    def.insertionLocal = toBoneLocal(restWorld, insertionBone, insertionWorld);
    def.restPath = makePath(originWorld, insertionWorld, bow);
    def.bellyProfile = profileFor(profile);
    const glm::vec3 fiber = insertionWorld - originWorld;
    def.fiberDirection = glm::length(fiber) > 1.0e-5f
        ? glm::normalize(fiber) : glm::vec3(0.0f, 1.0f, 0.0f);
    def.baseRadius = radius;
    def.volumeM3 = estimateVolume(def.restPath, radius, def.bellyProfile);
    def.contractionRange = contraction;
    def.stretchRange = contraction > 0.27f ? 0.18f : 0.12f;
    def.relaxBulge = 0.12f;
    def.restingActivation = 0.06f;
    def.fiberAngleDeg = pennationDeg;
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

}  // namespace

std::vector<MuscleDefinition> MuscleCatalogue::createDefaultHuman() {
    CharacterSkeleton skeleton;
    const auto restWorld = skeleton.restWorld();
    std::vector<MuscleDefinition> out;
    out.reserve(140);

    // ── Torso / pectoral girdle ─────────────────────────────────────────
    addBilateral(out, "pectoralis_major", "Pectoralis Major",
                 CharacterRegion::Thorax, restWorld,
                 CharacterBoneId::Sternum, {0.025f, 1.46f, 0.105f},
                 CharacterBoneId::LeftHumerus, {0.188f, 1.435f, 0.028f},
                 0.044f, ProfileKind::Convergent, 0, {0.0f, 0.025f, 0.018f});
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
    addBilateral(out, "trapezius", "Trapezius", CharacterRegion::Thorax,
                 restWorld, CharacterBoneId::Skull, {0.028f, 1.62f, -0.035f},
                 CharacterBoneId::LeftScapula, {0.165f, 1.48f, -0.062f},
                 0.034f, ProfileKind::Convergent, 0, {0.02f, 0.03f, 0.03f});
    addBilateral(out, "latissimus_dorsi", "Latissimus Dorsi",
                 CharacterRegion::Thorax, restWorld,
                 CharacterBoneId::Lumbar3, {0.055f, 1.19f, -0.082f},
                 CharacterBoneId::LeftHumerus, {0.205f, 1.43f, 0.005f},
                 0.042f, ProfileKind::Convergent, 0, {0.03f, 0.02f, -0.02f});
    addBilateral(out, "rhomboids", "Rhomboids", CharacterRegion::Thorax,
                 restWorld, CharacterBoneId::Thoracic2,
                 {0.015f, 1.42f, -0.085f}, CharacterBoneId::LeftScapula,
                 {0.115f, 1.45f, -0.09f}, 0.018f, ProfileKind::Strap, 2,
                 {0.0f, 0.0f, -0.012f});
    addBilateral(out, "serratus_anterior", "Serratus Anterior",
                 CharacterRegion::Thorax, restWorld,
                 CharacterBoneId::LeftRibsUpper, {0.115f, 1.385f, 0.035f},
                 CharacterBoneId::LeftScapula, {0.135f, 1.445f, -0.06f},
                 0.014f, ProfileKind::Strap, 1, {0.025f, 0.015f, 0.02f});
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

    // ── Upper arm / forearm ─────────────────────────────────────────────
    addBilateral(out, "biceps_brachii", "Biceps Brachii",
                 CharacterRegion::LeftUpperArm, restWorld,
                 CharacterBoneId::LeftScapula, {0.17f, 1.49f, 0.032f},
                 CharacterBoneId::LeftRadius, {0.222f, 1.195f, 0.018f},
                 0.032f, ProfileKind::Fusiform, 0, {0.015f, 0.0f, 0.02f});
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
                 "Forearm Extensor Carpi Radialis",
                 CharacterRegion::LeftForearm, restWorld,
                 CharacterBoneId::LeftHumerus, {0.228f, 1.19f, -0.006f},
                 CharacterBoneId::LeftMetacarpal3, {0.212f, 0.94f, 0.004f},
                 0.014f, ProfileKind::Strap, 0, {0.012f, 0.0f, -0.015f});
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

    // ── Intrinsic hands ────────────────────────────────────────────────
    addBilateral(out, "thenar", "Thenar Muscles",
                 CharacterRegion::LeftThumb, restWorld,
                 CharacterBoneId::LeftMetacarpal1, {0.226f, 0.94f, 0.022f},
                 CharacterBoneId::LeftThumbProximal, {0.246f, 0.905f, 0.022f},
                 0.010f, ProfileKind::Fusiform, 0, {0.008f, 0.0f, 0.008f},
                 0.24f);
    addBilateral(out, "hypothenar", "Hypothenar Muscles",
                 CharacterRegion::LeftLittleFinger, restWorld,
                 CharacterBoneId::LeftMetacarpal5, {0.184f, 0.945f, 0.012f},
                 CharacterBoneId::LeftLittleProximal, {0.178f, 0.902f, 0.006f},
                 0.009f, ProfileKind::Fusiform, 0, {-0.006f, 0.0f, 0.008f},
                 0.24f);
    addBilateral(out, "dorsal_interossei", "Dorsal Interossei",
                 CharacterRegion::LeftHand, restWorld,
                 CharacterBoneId::LeftMetacarpal3, {0.212f, 0.92f, 0.002f},
                 CharacterBoneId::LeftIndexProximal, {0.229f, 0.895f, 0.008f},
                 0.0055f, ProfileKind::Pennate, 1, {0.006f, 0.0f, 0.008f},
                 0.22f, 12.0f);
    addBilateral(out, "lumbricals", "Lumbrical Muscles",
                 CharacterRegion::LeftHand, restWorld,
                 CharacterBoneId::LeftMetacarpal3, {0.212f, 0.92f, 0.012f},
                 CharacterBoneId::LeftMiddleProximal, {0.212f, 0.88f, 0.012f},
                 0.0045f, ProfileKind::Fusiform, 2, {0.0f, 0.0f, 0.01f},
                 0.22f);

    // ── Breathing / diaphragm ──────────────────────────────────────────
    addMidline(out, "diaphragm", "Diaphragm", CharacterRegion::Thorax,
               restWorld, CharacterBoneId::Lumbar3, {0.0f, 1.21f, -0.02f},
               CharacterBoneId::Sternum, {0.0f, 1.40f, 0.092f}, 0.055f,
               ProfileKind::Convergent, 2, {0.0f, 0.06f, 0.03f}, 0.16f);

    // ── Facial muscles ─────────────────────────────────────────────────
    const float faceContraction = 0.24f;
    addBilateral(out, "frontalis", "Frontalis",
                 CharacterRegion::Face, restWorld,
                 CharacterBoneId::Skull, {0.02f, 1.775f, 0.075f},
                 CharacterBoneId::Skull, {0.03f, 1.745f, 0.095f},
                 0.009f, ProfileKind::Strap, 0, {0.0f, 0.0f, 0.008f},
                 faceContraction);
    addBilateral(out, "temporalis", "Temporalis",
                 CharacterRegion::Face, restWorld,
                 CharacterBoneId::Skull, {0.075f, 1.75f, 0.02f},
                 CharacterBoneId::Mandible, {0.055f, 1.675f, 0.045f},
                 0.018f, ProfileKind::Convergent, 1, {0.015f, 0.0f, 0.0f},
                 faceContraction);
    addBilateral(out, "orbicularis_oculi", "Orbicularis Oculi",
                 CharacterRegion::LeftEye, restWorld,
                 CharacterBoneId::Skull, {0.045f, 1.745f, 0.088f},
                 CharacterBoneId::Skull, {0.019f, 1.735f, 0.095f},
                 0.006f, ProfileKind::Sphincter, 0, {0.0f, 0.012f, 0.006f},
                 faceContraction);
    addBilateral(out, "zygomaticus_major", "Zygomaticus Major",
                 CharacterRegion::Face, restWorld,
                 CharacterBoneId::Skull, {0.05f, 1.715f, 0.07f},
                 CharacterBoneId::Skull, {0.026f, 1.675f, 0.098f},
                 0.0065f, ProfileKind::Strap, 0, {0.008f, 0.0f, 0.012f},
                 faceContraction);
    addBilateral(out, "zygomaticus_minor", "Zygomaticus Minor",
                 CharacterRegion::Face, restWorld,
                 CharacterBoneId::Skull, {0.04f, 1.72f, 0.08f},
                 CharacterBoneId::Skull, {0.021f, 1.682f, 0.105f},
                 0.0055f, ProfileKind::Strap, 0, {0.006f, 0.0f, 0.01f},
                 faceContraction);
    addBilateral(out, "risorius", "Risorius",
                 CharacterRegion::Face, restWorld,
                 CharacterBoneId::Skull, {0.055f, 1.69f, 0.06f},
                 CharacterBoneId::Mandible, {0.03f, 1.675f, 0.095f},
                 0.0055f, ProfileKind::Strap, 0, {0.006f, 0.0f, 0.012f},
                 faceContraction);
    addBilateral(out, "buccinator", "Buccinator",
                 CharacterRegion::Face, restWorld,
                 CharacterBoneId::Skull, {0.045f, 1.685f, 0.05f},
                 CharacterBoneId::Mandible, {0.025f, 1.674f, 0.09f},
                 0.010f, ProfileKind::Convergent, 2, {0.008f, 0.0f, 0.02f},
                 faceContraction);
    addBilateral(out, "masseter", "Masseter",
                 CharacterRegion::Face, restWorld,
                 CharacterBoneId::Skull, {0.06f, 1.72f, 0.045f},
                 CharacterBoneId::Mandible, {0.045f, 1.655f, 0.025f},
                 0.015f, ProfileKind::Pennate, 0, {0.008f, 0.0f, 0.012f},
                 faceContraction, 8.0f);
    addBilateral(out, "orbicularis_oris", "Orbicularis Oris",
                 CharacterRegion::Mouth, restWorld,
                 CharacterBoneId::Mandible, {0.024f, 1.678f, 0.098f},
                 CharacterBoneId::Mandible, {0.0f, 1.672f, 0.101f},
                 0.006f, ProfileKind::Sphincter, 0, {0.0f, 0.008f, 0.006f},
                 faceContraction);
    addBilateral(out, "mentalis", "Mentalis",
                 CharacterRegion::Face, restWorld,
                 CharacterBoneId::Mandible, {0.012f, 1.64f, 0.085f},
                 CharacterBoneId::Mandible, {0.012f, 1.655f, 0.095f},
                 0.006f, ProfileKind::Strap, 0, {0.0f, 0.0f, 0.008f},
                 faceContraction);
    addBilateral(out, "depressor_anguli_oris", "Depressor Anguli Oris",
                 CharacterRegion::Face, restWorld,
                 CharacterBoneId::Mandible, {0.04f, 1.64f, 0.06f},
                 CharacterBoneId::Mandible, {0.028f, 1.675f, 0.095f},
                 0.006f, ProfileKind::Strap, 0, {0.006f, 0.0f, 0.01f},
                 faceContraction);
    addBilateral(out, "nasalis", "Nasalis",
                 CharacterRegion::Nose, restWorld,
                 CharacterBoneId::Skull, {0.012f, 1.705f, 0.085f},
                 CharacterBoneId::Skull, {0.012f, 1.695f, 0.105f},
                 0.005f, ProfileKind::Strap, 0, {0.004f, 0.0f, 0.008f},
                 faceContraction);
    addBilateral(out, "platysma", "Platysma",
                 CharacterRegion::Neck, restWorld,
                 CharacterBoneId::LeftClavicle, {0.05f, 1.52f, 0.06f},
                 CharacterBoneId::Mandible, {0.03f, 1.66f, 0.07f},
                 0.008f, ProfileKind::Strap, 0, {0.01f, 0.0f, 0.015f},
                 faceContraction);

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
    }
    return true;
}
