#include "src/core/character/FasciaCatalogue.hpp"

#include <cmath>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/character/CharacterSkeleton.hpp"

namespace {

CharacterRegion mirrorRegion(CharacterRegion region) {
    switch (region) {
        case CharacterRegion::LeftUpperArm: return CharacterRegion::RightUpperArm;
        case CharacterRegion::LeftForearm: return CharacterRegion::RightForearm;
        case CharacterRegion::LeftHand: return CharacterRegion::RightHand;
        case CharacterRegion::LeftThigh: return CharacterRegion::RightThigh;
        case CharacterRegion::LeftLowerLeg: return CharacterRegion::RightLowerLeg;
        case CharacterRegion::LeftFoot: return CharacterRegion::RightFoot;
        case CharacterRegion::LeftFootToes: return CharacterRegion::RightFootToes;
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
    return glm::vec3(glm::inverse(restWorld[static_cast<size_t>(bone)]) *
                     glm::vec4(worldPoint, 1.0f));
}

std::vector<glm::vec3> makePath(const glm::vec3& a, const glm::vec3& b,
                                const glm::vec3& bow, int samples = 5) {
    std::vector<glm::vec3> path;
    for (int i = 0; i < samples; ++i) {
        const float t = samples > 1
            ? static_cast<float>(i) / static_cast<float>(samples - 1)
            : 0.0f;
        path.push_back(glm::mix(a, b, t) + bow * std::sin(glm::pi<float>() * t));
    }
    return path;
}

void addOne(std::vector<FasciaDefinition>& out, const std::string& id,
            const std::string& display, AnatomicalLayer layer,
            CharacterRegion region,
            const std::array<glm::mat4, kCharacterBoneCount>& restWorld,
            CharacterBoneId boneA, const glm::vec3& pointAWorld,
            CharacterBoneId boneB, const glm::vec3& pointBWorld,
            const std::vector<glm::vec3>& path, float thickness, float width,
            float stiffness, bool wrapsJoint) {
    FasciaDefinition def;
    def.id = id;
    def.displayName = display;
    def.layer = layer;
    def.region = region;
    def.boneA = boneA;
    def.boneB = boneB;
    def.pointALocal = toBoneLocal(restWorld, boneA, pointAWorld);
    def.pointBLocal = toBoneLocal(restWorld, boneB, pointBWorld);
    def.restPath = path;
    def.thickness = thickness;
    def.width = width;
    def.stiffness = stiffness;
    def.wrapsJoint = wrapsJoint;
    out.push_back(std::move(def));
}

void addBilateral(std::vector<FasciaDefinition>& out, const char* base,
                  const char* display, AnatomicalLayer layer,
                  CharacterRegion regionLeft,
                  const std::array<glm::mat4, kCharacterBoneCount>& restWorld,
                  CharacterBoneId boneALeft, const glm::vec3& pointAWorld,
                  CharacterBoneId boneBLeft, const glm::vec3& pointBWorld,
                  const glm::vec3& bow, float thickness, float width,
                  float stiffness, bool wrapsJoint) {
    const std::vector<glm::vec3> leftPath =
        makePath(pointAWorld, pointBWorld, bow);
    addOne(out, std::string("fascia.") + base + ".left",
           std::string(display) + " Left", layer, regionLeft, restWorld,
           boneALeft, pointAWorld, boneBLeft, pointBWorld, leftPath,
           thickness, width, stiffness, wrapsJoint);
    std::vector<glm::vec3> rightPath;
    for (const glm::vec3& p : leftPath) rightPath.push_back(mirrorPoint(p));
    addOne(out, std::string("fascia.") + base + ".right",
           std::string(display) + " Right", layer, mirrorRegion(regionLeft),
           restWorld, mirrorBone(boneALeft), mirrorPoint(pointAWorld),
           mirrorBone(boneBLeft), mirrorPoint(pointBWorld), rightPath,
           thickness, width, stiffness, wrapsJoint);
}

void addLigamentBilateral(std::vector<FasciaDefinition>& out, const char* base,
                          const char* display,
                          const std::array<glm::mat4, kCharacterBoneCount>& restWorld,
                          CharacterRegion regionLeft,
                          CharacterBoneId boneALeft,
                          const glm::vec3& pointAWorld,
                          CharacterBoneId boneBLeft,
                          const glm::vec3& pointBWorld, float thickness,
                          float width, float stiffness) {
    addBilateral(out, base, display, AnatomicalLayer::LigamentCapsule,
                 regionLeft, restWorld, boneALeft, pointAWorld, boneBLeft,
                 pointBWorld, glm::vec3(0.0f), thickness, width, stiffness,
                 true);
}

}  // namespace

std::vector<FasciaDefinition> FasciaCatalogue::createDefaultHuman() {
    CharacterSkeleton skeleton;
    const auto restWorld = skeleton.restWorld();
    std::vector<FasciaDefinition> out;
    out.reserve(64);

    // ── Superficial fascia ─────────────────────────────────────────────
    addBilateral(out, "superficial_fascia_thigh", "Superficial Fascia Thigh",
                 AnatomicalLayer::FasciaSuperficial,
                 CharacterRegion::LeftThigh, restWorld,
                 CharacterBoneId::Pelvis, {0.10f, 0.95f, 0.0f},
                 CharacterBoneId::LeftKnee, {0.09f, 0.51f, 0.01f},
                 {0.035f, 0.0f, 0.025f}, 0.0018f, 0.055f, 0.35f, false);
    addBilateral(out, "superficial_fascia_arm", "Superficial Fascia Arm",
                 AnatomicalLayer::FasciaSuperficial,
                 CharacterRegion::LeftUpperArm, restWorld,
                 CharacterBoneId::LeftShoulder, {0.205f, 1.47f, 0.0f},
                 CharacterBoneId::LeftElbow, {0.205f, 1.21f, 0.0f},
                 {0.025f, 0.0f, 0.02f}, 0.0016f, 0.045f, 0.32f, false);
    addOne(out, "fascia.superficial_fascia_abdomen", "Superficial Fascia Abdomen",
           AnatomicalLayer::FasciaSuperficial, CharacterRegion::Abdomen,
           restWorld, CharacterBoneId::Pelvis, {0.0f, 0.99f, 0.095f},
           CharacterBoneId::Chest, {0.0f, 1.31f, 0.10f},
           makePath({0.0f, 0.99f, 0.095f}, {0.0f, 1.31f, 0.10f},
                    {0.0f, 0.0f, 0.028f}), 0.0018f, 0.10f, 0.30f, false);

    // ── Deep investing fascia / aponeuroses / septa / retinacula ──────
    addBilateral(out, "fascia_lata", "Fascia Lata",
                 AnatomicalLayer::FasciaDeep, CharacterRegion::LeftThigh,
                 restWorld, CharacterBoneId::Pelvis, {0.112f, 0.985f, 0.015f},
                 CharacterBoneId::LeftTibia, {0.108f, 0.52f, 0.012f},
                 {0.045f, 0.0f, 0.0f}, 0.0022f, 0.065f, 1.10f, false);
    addOne(out, "fascia.thoracolumbar_fascia", "Thoracolumbar Fascia",
           AnatomicalLayer::FasciaDeep, CharacterRegion::Thorax, restWorld,
           CharacterBoneId::Sacrum, {0.0f, 0.94f, -0.075f},
           CharacterBoneId::Thoracic3, {0.0f, 1.45f, -0.085f},
           makePath({0.0f, 0.94f, -0.075f}, {0.0f, 1.45f, -0.085f},
                    {0.0f, 0.0f, -0.02f}), 0.0024f, 0.115f, 1.35f, false);
    addBilateral(out, "rectus_sheath", "Rectus Sheath",
                 AnatomicalLayer::FasciaDeep, CharacterRegion::Abdomen,
                 restWorld, CharacterBoneId::Pelvis, {0.035f, 0.98f, 0.098f},
                 CharacterBoneId::LeftRibsLower, {0.04f, 1.34f, 0.102f},
                 {0.0f, 0.0f, 0.008f}, 0.0020f, 0.08f, 1.15f, false);
    addBilateral(out, "palmar_aponeurosis", "Palmar Aponeurosis",
                 AnatomicalLayer::FasciaDeep, CharacterRegion::LeftHand,
                 restWorld, CharacterBoneId::LeftCarpals,
                 {0.205f, 0.945f, 0.022f}, CharacterBoneId::LeftMetacarpal3,
                 {0.212f, 0.895f, 0.022f}, {0.0f, 0.0f, 0.006f},
                 0.0014f, 0.05f, 0.95f, false);
    addBilateral(out, "plantar_aponeurosis", "Plantar Aponeurosis",
                 AnatomicalLayer::FasciaDeep, CharacterRegion::LeftFoot,
                 restWorld, CharacterBoneId::LeftTarsals,
                 {0.09f, 0.032f, -0.052f}, CharacterBoneId::LeftMetatarsal3,
                 {0.096f, 0.026f, 0.052f}, {0.0f, -0.025f, 0.0f},
                 0.0018f, 0.06f, 1.30f, false);
    addBilateral(out, "lateral_arm_septum", "Lateral Intermuscular Septum Arm",
                 AnatomicalLayer::FasciaDeep, CharacterRegion::LeftUpperArm,
                 restWorld, CharacterBoneId::LeftShoulder,
                 {0.235f, 1.46f, 0.0f}, CharacterBoneId::LeftElbow,
                 {0.225f, 1.22f, 0.0f}, {0.012f, 0.0f, 0.0f},
                 0.0018f, 0.030f, 1.05f, false);
    addBilateral(out, "lateral_thigh_septum", "Lateral Intermuscular Septum Thigh",
                 AnatomicalLayer::FasciaDeep, CharacterRegion::LeftThigh,
                 restWorld, CharacterBoneId::LeftFemur,
                 {0.14f, 0.88f, 0.0f}, CharacterBoneId::LeftKnee,
                 {0.11f, 0.52f, 0.0f}, {0.015f, 0.0f, 0.0f},
                 0.0020f, 0.035f, 1.20f, false);
    addBilateral(out, "flexor_retinaculum", "Flexor Retinaculum",
                 AnatomicalLayer::FasciaDeep, CharacterRegion::LeftHand,
                 restWorld, CharacterBoneId::LeftCarpals,
                 {0.185f, 0.945f, 0.016f}, CharacterBoneId::LeftCarpals,
                 {0.225f, 0.945f, 0.016f}, {0.0f, 0.0f, 0.012f},
                 0.0018f, 0.022f, 1.25f, false);
    addBilateral(out, "extensor_retinaculum", "Extensor Retinaculum",
                 AnatomicalLayer::FasciaDeep, CharacterRegion::LeftHand,
                 restWorld, CharacterBoneId::LeftCarpals,
                 {0.185f, 0.945f, -0.012f}, CharacterBoneId::LeftCarpals,
                 {0.225f, 0.945f, -0.012f}, {0.0f, 0.0f, -0.008f},
                 0.0015f, 0.020f, 1.10f, false);
    addBilateral(out, "tendon_sheath_carpal", "Carpal Tendon Sheath",
                 AnatomicalLayer::FasciaDeep, CharacterRegion::LeftHand,
                 restWorld, CharacterBoneId::LeftCarpals,
                 {0.205f, 0.955f, 0.012f}, CharacterBoneId::LeftCarpals,
                 {0.205f, 0.925f, 0.012f}, {0.0f, 0.0f, 0.006f},
                 0.0025f, 0.028f, 0.65f, false);
    addBilateral(out, "tendon_sheath_achilles", "Achilles Tendon Sheath",
                 AnatomicalLayer::FasciaDeep,
                 CharacterRegion::LeftLowerLeg, restWorld,
                 CharacterBoneId::LeftTibia, {0.09f, 0.29f, -0.048f},
                 CharacterBoneId::LeftTarsals, {0.09f, 0.055f, -0.058f},
                 {0.0f, 0.0f, -0.02f}, 0.0022f, 0.020f, 0.55f, true);

    // ── Joint capsules ────────────────────────────────────────────────
    addBilateral(out, "shoulder_capsule", "Shoulder Joint Capsule",
                 AnatomicalLayer::LigamentCapsule,
                 CharacterRegion::LeftUpperArm, restWorld,
                 CharacterBoneId::LeftScapula, {0.18f, 1.47f, 0.0f},
                 CharacterBoneId::LeftHumerus, {0.215f, 1.45f, 0.0f},
                 {0.025f, 0.015f, 0.02f}, 0.0030f, 0.06f, 1.5f, true);
    addBilateral(out, "elbow_capsule", "Elbow Joint Capsule",
                 AnatomicalLayer::LigamentCapsule,
                 CharacterRegion::LeftForearm, restWorld,
                 CharacterBoneId::LeftHumerus, {0.205f, 1.22f, 0.0f},
                 CharacterBoneId::LeftRadius, {0.215f, 1.20f, 0.0f},
                 {0.0f, 0.0f, 0.02f}, 0.0025f, 0.045f, 1.35f, true);
    addBilateral(out, "wrist_capsule", "Wrist Joint Capsule",
                 AnatomicalLayer::LigamentCapsule,
                 CharacterRegion::LeftHand, restWorld,
                 CharacterBoneId::LeftRadius, {0.215f, 0.985f, 0.0f},
                 CharacterBoneId::LeftCarpals, {0.205f, 0.945f, 0.0f},
                 {0.0f, 0.0f, 0.018f}, 0.0022f, 0.04f, 1.20f, true);
    addBilateral(out, "hip_capsule", "Hip Joint Capsule",
                 AnatomicalLayer::LigamentCapsule,
                 CharacterRegion::LeftThigh, restWorld,
                 CharacterBoneId::Pelvis, {0.09f, 0.96f, 0.0f},
                 CharacterBoneId::LeftFemur, {0.09f, 0.90f, 0.0f},
                 {0.035f, 0.0f, 0.02f}, 0.0032f, 0.065f, 1.6f, true);
    addBilateral(out, "knee_capsule", "Knee Joint Capsule",
                 AnatomicalLayer::LigamentCapsule,
                 CharacterRegion::LeftThigh, restWorld,
                 CharacterBoneId::LeftFemur, {0.09f, 0.53f, 0.0f},
                 CharacterBoneId::LeftTibia, {0.09f, 0.49f, 0.0f},
                 {0.0f, 0.0f, 0.025f}, 0.0030f, 0.075f, 1.5f, true);
    addBilateral(out, "ankle_capsule", "Ankle Joint Capsule",
                 AnatomicalLayer::LigamentCapsule,
                 CharacterRegion::LeftFoot, restWorld,
                 CharacterBoneId::LeftTibia, {0.09f, 0.11f, 0.0f},
                 CharacterBoneId::LeftTarsals, {0.09f, 0.065f, -0.01f},
                 {0.0f, 0.0f, 0.015f}, 0.0026f, 0.055f, 1.35f, true);

    // ── Knee and ankle ligaments ──────────────────────────────────────
    addLigamentBilateral(out, "acl", "Anterior Cruciate Ligament", restWorld,
                         CharacterRegion::LeftThigh, CharacterBoneId::LeftFemur,
                         {0.095f, 0.51f, 0.02f}, CharacterBoneId::LeftTibia,
                         {0.085f, 0.485f, 0.015f}, 0.0018f, 0.012f, 1.8f);
    addLigamentBilateral(out, "pcl", "Posterior Cruciate Ligament", restWorld,
                         CharacterRegion::LeftThigh, CharacterBoneId::LeftFemur,
                         {0.085f, 0.51f, -0.02f}, CharacterBoneId::LeftTibia,
                         {0.095f, 0.485f, -0.015f}, 0.0018f, 0.012f, 1.8f);
    addLigamentBilateral(out, "mcl", "Medial Collateral Ligament", restWorld,
                         CharacterRegion::LeftThigh, CharacterBoneId::LeftFemur,
                         {0.055f, 0.52f, 0.0f}, CharacterBoneId::LeftTibia,
                         {0.06f, 0.48f, 0.0f}, 0.0016f, 0.018f, 1.6f);
    addLigamentBilateral(out, "lcl", "Lateral Collateral Ligament", restWorld,
                         CharacterRegion::LeftThigh, CharacterBoneId::LeftFemur,
                         {0.125f, 0.52f, 0.0f}, CharacterBoneId::LeftFibula,
                         {0.124f, 0.48f, 0.0f}, 0.0016f, 0.015f, 1.6f);
    addLigamentBilateral(out, "ankle_lateral", "Ankle Lateral Ligament",
                         restWorld, CharacterRegion::LeftFoot,
                         CharacterBoneId::LeftFibula, {0.118f, 0.085f, -0.01f},
                         CharacterBoneId::LeftTarsals, {0.10f, 0.06f, -0.02f},
                         0.0014f, 0.014f, 1.4f);
    addLigamentBilateral(out, "ankle_medial", "Ankle Medial (Deltoid) Ligament",
                         restWorld, CharacterRegion::LeftFoot,
                         CharacterBoneId::LeftTibia, {0.065f, 0.09f, 0.0f},
                         CharacterBoneId::LeftTarsals, {0.08f, 0.06f, -0.01f},
                         0.0015f, 0.016f, 1.4f);

    // ── Toe plantar ligaments (5 per foot) ────────────────────────────
    struct ToeLigament {
        const char* name;
        CharacterBoneId boneA;
        CharacterBoneId boneB;
        glm::vec3 worldA;
        glm::vec3 worldB;
    };
    const ToeLigament toeLigaments[5] = {
        {"hallux", CharacterBoneId::LeftMetatarsal1,
         CharacterBoneId::LeftHalluxProximal, {0.068f, 0.032f, 0.03f},
         {0.068f, 0.022f, 0.05f}},
        {"toe2", CharacterBoneId::LeftMetatarsal2,
         CharacterBoneId::LeftToe2Proximal, {0.082f, 0.031f, 0.032f},
         {0.082f, 0.021f, 0.054f}},
        {"toe3", CharacterBoneId::LeftMetatarsal3,
         CharacterBoneId::LeftToe3Proximal, {0.096f, 0.031f, 0.03f},
         {0.096f, 0.021f, 0.052f}},
        {"toe4", CharacterBoneId::LeftMetatarsal4,
         CharacterBoneId::LeftToe4Proximal, {0.109f, 0.031f, 0.026f},
         {0.109f, 0.021f, 0.046f}},
        {"toe5", CharacterBoneId::LeftMetatarsal5,
         CharacterBoneId::LeftToe5Proximal, {0.121f, 0.031f, 0.02f},
         {0.121f, 0.021f, 0.038f}},
    };
    for (const ToeLigament& toe : toeLigaments) {
        const std::vector<glm::vec3> path =
            makePath(toe.worldA, toe.worldB, {0.0f, -0.008f, 0.0f}, 3);
        addOne(out, std::string("ligament.plantar_plate_") + toe.name + ".left",
               std::string("Plantar Plate ") + toe.name + " Left",
               AnatomicalLayer::LigamentCapsule,
               CharacterRegion::LeftFootToes, restWorld, toe.boneA, toe.worldA,
               toe.boneB, toe.worldB, path, 0.0012f, 0.010f, 1.25f, true);
        std::vector<glm::vec3> rightPath;
        for (const glm::vec3& p : path) rightPath.push_back(mirrorPoint(p));
        addOne(out, std::string("ligament.plantar_plate_") + toe.name + ".right",
               std::string("Plantar Plate ") + toe.name + " Right",
               AnatomicalLayer::LigamentCapsule,
               CharacterRegion::RightFootToes, restWorld,
               mirrorBone(toe.boneA), mirrorPoint(toe.worldA),
               mirrorBone(toe.boneB), mirrorPoint(toe.worldB), rightPath,
               0.0012f, 0.010f, 1.25f, true);
    }

    return out;
}

const FasciaDefinition* FasciaCatalogue::find(
    const std::vector<FasciaDefinition>& fascia, const char* id) {
    if (!id) return nullptr;
    for (const FasciaDefinition& f : fascia) {
        if (f.id == id) return &f;
    }
    return nullptr;
}

bool FasciaCatalogue::validate(const std::vector<FasciaDefinition>& fascia,
                               std::string* error) {
    if (fascia.empty()) {
        if (error) *error = "fascia catalogue is empty";
        return false;
    }
    for (size_t i = 0; i < fascia.size(); ++i) {
        if (!fascia[i].valid()) {
            if (error) *error = "invalid fascia definition at index " +
                                std::to_string(i) + ": " + fascia[i].id;
            return false;
        }
        for (size_t j = i + 1; j < fascia.size(); ++j) {
            if (fascia[i].id == fascia[j].id) {
                if (error) *error = "duplicate fascia id " + fascia[i].id;
                return false;
            }
        }
    }
    return true;
}
