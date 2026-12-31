#include "src/core/character/FasciaCatalogue.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/CharacterThoracicCageLandmarks.hpp"
#include "src/core/character/CharacterPelvicGirdleLandmarks.hpp"
#include "src/core/character/CharacterShoulderGirdleLandmarks.hpp"
#include "src/core/character/CharacterUpperLimbLandmarks.hpp"
#include "src/core/character/CharacterLowerLimbLandmarks.hpp"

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
        case CharacterBoneId::LeftScaphoid: return CharacterBoneId::RightScaphoid;
        case CharacterBoneId::RightScaphoid: return CharacterBoneId::LeftScaphoid;
        case CharacterBoneId::LeftLunate: return CharacterBoneId::RightLunate;
        case CharacterBoneId::RightLunate: return CharacterBoneId::LeftLunate;
        case CharacterBoneId::LeftTriquetrum: return CharacterBoneId::RightTriquetrum;
        case CharacterBoneId::RightTriquetrum: return CharacterBoneId::LeftTriquetrum;
        case CharacterBoneId::LeftPisiform: return CharacterBoneId::RightPisiform;
        case CharacterBoneId::RightPisiform: return CharacterBoneId::LeftPisiform;
        case CharacterBoneId::LeftTrapezium: return CharacterBoneId::RightTrapezium;
        case CharacterBoneId::RightTrapezium: return CharacterBoneId::LeftTrapezium;
        case CharacterBoneId::LeftTrapezoid: return CharacterBoneId::RightTrapezoid;
        case CharacterBoneId::RightTrapezoid: return CharacterBoneId::LeftTrapezoid;
        case CharacterBoneId::LeftCapitate: return CharacterBoneId::RightCapitate;
        case CharacterBoneId::RightCapitate: return CharacterBoneId::LeftCapitate;
        case CharacterBoneId::LeftHamate: return CharacterBoneId::RightHamate;
        case CharacterBoneId::RightHamate: return CharacterBoneId::LeftHamate;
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
        case CharacterBoneId::LeftInferiorNasalConcha: return CharacterBoneId::RightInferiorNasalConcha;
        case CharacterBoneId::LeftTemporal: return CharacterBoneId::RightTemporal;
        case CharacterBoneId::LeftParietal: return CharacterBoneId::RightParietal;
        case CharacterBoneId::LeftRib1: return CharacterBoneId::RightRib1;
        case CharacterBoneId::RightRib1: return CharacterBoneId::LeftRib1;
        case CharacterBoneId::LeftRib2: return CharacterBoneId::RightRib2;
        case CharacterBoneId::RightRib2: return CharacterBoneId::LeftRib2;
        case CharacterBoneId::LeftRib3: return CharacterBoneId::RightRib3;
        case CharacterBoneId::RightRib3: return CharacterBoneId::LeftRib3;
        case CharacterBoneId::LeftRib4: return CharacterBoneId::RightRib4;
        case CharacterBoneId::RightRib4: return CharacterBoneId::LeftRib4;
        case CharacterBoneId::LeftRib5: return CharacterBoneId::RightRib5;
        case CharacterBoneId::RightRib5: return CharacterBoneId::LeftRib5;
        case CharacterBoneId::LeftRib6: return CharacterBoneId::RightRib6;
        case CharacterBoneId::RightRib6: return CharacterBoneId::LeftRib6;
        case CharacterBoneId::LeftRib7: return CharacterBoneId::RightRib7;
        case CharacterBoneId::RightRib7: return CharacterBoneId::LeftRib7;
        case CharacterBoneId::LeftRib8: return CharacterBoneId::RightRib8;
        case CharacterBoneId::RightRib8: return CharacterBoneId::LeftRib8;
        case CharacterBoneId::LeftRib9: return CharacterBoneId::RightRib9;
        case CharacterBoneId::RightRib9: return CharacterBoneId::LeftRib9;
        case CharacterBoneId::LeftRib10: return CharacterBoneId::RightRib10;
        case CharacterBoneId::RightRib10: return CharacterBoneId::LeftRib10;
        case CharacterBoneId::LeftRib11: return CharacterBoneId::RightRib11;
        case CharacterBoneId::RightRib11: return CharacterBoneId::LeftRib11;
        case CharacterBoneId::LeftRib12: return CharacterBoneId::RightRib12;
        case CharacterBoneId::RightRib12: return CharacterBoneId::LeftRib12;
        case CharacterBoneId::LeftCalcaneus: return CharacterBoneId::RightCalcaneus;
        case CharacterBoneId::RightCalcaneus: return CharacterBoneId::LeftCalcaneus;
        case CharacterBoneId::LeftTalus: return CharacterBoneId::RightTalus;
        case CharacterBoneId::RightTalus: return CharacterBoneId::LeftTalus;
        case CharacterBoneId::LeftNavicular: return CharacterBoneId::RightNavicular;
        case CharacterBoneId::RightNavicular: return CharacterBoneId::LeftNavicular;
        case CharacterBoneId::LeftCuboid: return CharacterBoneId::RightCuboid;
        case CharacterBoneId::RightCuboid: return CharacterBoneId::LeftCuboid;
        case CharacterBoneId::LeftMedialCuneiform: return CharacterBoneId::RightMedialCuneiform;
        case CharacterBoneId::RightMedialCuneiform: return CharacterBoneId::LeftMedialCuneiform;
        case CharacterBoneId::LeftIntermediateCuneiform: return CharacterBoneId::RightIntermediateCuneiform;
        case CharacterBoneId::RightIntermediateCuneiform: return CharacterBoneId::LeftIntermediateCuneiform;
        case CharacterBoneId::LeftLateralCuneiform: return CharacterBoneId::RightLateralCuneiform;
        case CharacterBoneId::RightLateralCuneiform: return CharacterBoneId::LeftLateralCuneiform;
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

std::string fasciaSide(const std::string& id) {
    if (id.size() >= 5 && id.compare(id.size() - 5, 5, ".left") == 0) return "left";
    if (id.size() >= 6 && id.compare(id.size() - 6, 6, ".right") == 0) return "right";
    return "midline";
}

std::vector<std::string> splitFasciaNames(const std::string& text) {
    std::vector<std::string> out;
    std::string current;
    for (char c : text) {
        if (c == ';' || c == ',' || c == ' ') {
            if (!current.empty()) out.push_back(current);
            current.clear();
        } else {
            current.push_back(c);
        }
    }
    if (!current.empty()) out.push_back(current);
    return out;
}

std::vector<std::string> defaultRegionMuscles(CharacterRegion region) {
    switch (region) {
        case CharacterRegion::Head:
        case CharacterRegion::Face:
            return {"frontalis", "occipitalis", "orbicularis_oculi"};
        case CharacterRegion::Neck:
            return {"sternocleidomastoid", "scalenus_anterior", "longus_colli"};
        case CharacterRegion::Thorax:
            return {"pectoralis_major", "latissimus_dorsi", "serratus_anterior",
                    "intercostales_interni"};
        case CharacterRegion::Abdomen:
            return {"rectus_abdominis", "obliques_external",
                    "transversus_abdominis"};
        case CharacterRegion::Pelvis:
            return {"gluteus_maximus", "piriformis", "obturator_internus"};
        case CharacterRegion::LeftUpperArm:
        case CharacterRegion::RightUpperArm:
            return {"deltoid_lateral", "biceps_long_head", "triceps_long_head",
                    "supraspinatus"};
        case CharacterRegion::LeftForearm:
        case CharacterRegion::RightForearm:
            return {"forearm_flexor_digitorum_superficialis",
                    "forearm_extensor_digitorum", "brachioradialis"};
        case CharacterRegion::LeftHand:
        case CharacterRegion::RightHand:
        case CharacterRegion::LeftThumb:
        case CharacterRegion::RightThumb:
        case CharacterRegion::LeftIndexFinger:
        case CharacterRegion::RightIndexFinger:
        case CharacterRegion::LeftMiddleFinger:
        case CharacterRegion::RightMiddleFinger:
        case CharacterRegion::LeftRingFinger:
        case CharacterRegion::RightRingFinger:
        case CharacterRegion::LeftLittleFinger:
        case CharacterRegion::RightLittleFinger:
            return {"abductor_pollicis_brevis", "lumbrical_1",
                    "dorsal_interossei_1"};
        case CharacterRegion::LeftThigh:
        case CharacterRegion::RightThigh:
            return {"rectus_femoris", "vastus_lateralis", "adductor_magnus",
                    "biceps_femoris_long_head"};
        case CharacterRegion::LeftLowerLeg:
        case CharacterRegion::RightLowerLeg:
            return {"tibialis_anterior", "gastrocnemius_medialis", "soleus",
                    "tibialis_posterior"};
        case CharacterRegion::LeftFoot:
        case CharacterRegion::RightFoot:
        case CharacterRegion::LeftFootToes:
        case CharacterRegion::RightFootToes:
            return {"extensor_digitorum_brevis", "abductor_hallucis",
                    "flexor_digitorum_brevis"};
        default:
            return {"rectus_abdominis"};
    }
}

ConnectiveTissueClass inferClassification(const std::string& id,
                                          AnatomicalLayer layer) {
    if (layer == AnatomicalLayer::FasciaSuperficial)
        return ConnectiveTissueClass::FasciaSuperficial;
    if (layer == AnatomicalLayer::LigamentCapsule) {
        if (id.find("capsule") != std::string::npos)
            return ConnectiveTissueClass::JointCapsule;
        return ConnectiveTissueClass::Ligament;
    }
    if (id.find("retinaculum") != std::string::npos)
        return ConnectiveTissueClass::Retinaculum;
    if (id.find("septum") != std::string::npos)
        return ConnectiveTissueClass::IntermuscularSeptum;
    if (id.find("sheath") != std::string::npos)
        return ConnectiveTissueClass::TendonSheath;
    if (id.find("aponeurosis") != std::string::npos ||
        id.find("rectus_sheath") != std::string::npos ||
        id.find("iliotibial") != std::string::npos)
        return ConnectiveTissueClass::Aponeurosis;
    return ConnectiveTissueClass::FasciaDeep;
}

std::string fasciaGeometryKind(ConnectiveTissueClass cls, float width,
                               float thickness) {
    switch (cls) {
        case ConnectiveTissueClass::Ligament: return "ligament_bundle";
        case ConnectiveTissueClass::JointCapsule: return "capsule";
        case ConnectiveTissueClass::IntermuscularSeptum: return "septum";
        case ConnectiveTissueClass::Retinaculum: return "retinaculum";
        case ConnectiveTissueClass::TendonSheath: return "sheath";
        case ConnectiveTissueClass::Aponeurosis: return "aponeurosis";
        case ConnectiveTissueClass::FasciaSuperficial: return "sheet";
        case ConnectiveTissueClass::FasciaDeep:
            return width >= thickness * 4.0f ? "sheet" : "cord";
        default: return "sheet";
    }
}

std::string fasciaPassage(const std::string& id) {
    if (id.find("carpal") != std::string::npos ||
        id.find("flexor_retinaculum") != std::string::npos ||
        id.find("palmar") != std::string::npos ||
        id.find("intercarpal_palmar") != std::string::npos)
        return "carpal tunnel";
    if (id.find("extensor_retinaculum") != std::string::npos ||
        id.find("dorsal_hand") != std::string::npos)
        return "wrist extensor compartment";
    if (id.find("inguinal") != std::string::npos) return "inguinal canal";
    if (id.find("iliopsoas") != std::string::npos ||
        id.find("iliac_fascia") != std::string::npos)
        return "femoral triangle";
    if (id.find("popliteal") != std::string::npos ||
        id.find("arcuate") != std::string::npos)
        return "popliteal fossa";
    if (id.find("tarsal") != std::string::npos ||
        id.find("tibialis_posterior") != std::string::npos ||
        id.find("flexor_hallucis") != std::string::npos ||
        id.find("flexor_digitorum") != std::string::npos)
        return "tarsal tunnel";
    if (id.find("axillary") != std::string::npos ||
        id.find("clavipectoral") != std::string::npos ||
        id.find("costocoracoid") != std::string::npos)
        return "axillary passage";
    if (id.find("plantar") != std::string::npos) return "plantar foot";
    if (id.find("achilles") != std::string::npos) return "posterior ankle";
    if (id.find("shoulder") != std::string::npos ||
        id.find("glenohumeral") != std::string::npos ||
        id.find("coraco") != std::string::npos)
        return "shoulder joint space";
    if (id.find("sacrotuberous") != std::string::npos ||
        id.find("sacrospinous") != std::string::npos ||
        id.find("piriformis") != std::string::npos)
        return "sciatic foramina";
    if (id.find("adductor") != std::string::npos)
        return "adductor canal";
    if (id.find("cubital") != std::string::npos ||
        id.find("ulnar_collateral") != std::string::npos)
        return "cubital tunnel";
    return "anatomical compartment boundary";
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
    const float scale = CharacterSkeleton::statureScale();
    const glm::vec3 calibratedA =
        CharacterSkeleton::calibratedRestPoint(boneA, pointAWorld);
    const glm::vec3 calibratedB =
        CharacterSkeleton::calibratedRestPoint(boneB, pointBWorld);
    std::vector<glm::vec3> calibratedPath = path;
    for (glm::vec3& p : calibratedPath)
        p = CharacterSkeleton::calibratedRegionPoint(region, p);
    if (!calibratedPath.empty()) {
        calibratedPath.front() = calibratedA;
        calibratedPath.back() = calibratedB;
    }
    def.pointALocal = toBoneLocal(restWorld, boneA, calibratedA);
    def.pointBLocal = toBoneLocal(restWorld, boneB, calibratedB);
    def.restPath = std::move(calibratedPath);
    def.thickness = thickness * scale;
    def.width = width * scale;
    def.stiffness = stiffness;
    def.wrapsJoint = wrapsJoint;
    def.classification = inferClassification(id, layer);
    def.side = fasciaSide(id);
    def.attachmentDescription =
        std::string("attachment from ") + characterBoneDisplayName(boneA) +
        " to " + characterBoneDisplayName(boneB) + " over the " +
        characterRegionDisplayName(region) + " region";
    def.associatedBones.push_back(boneA);
    if (boneB != boneA) def.associatedBones.push_back(boneB);
    def.associatedMuscles = defaultRegionMuscles(region);
    def.geometryKind = fasciaGeometryKind(def.classification, def.width,
                                          def.thickness);
    def.fiberOrientation =
        (def.geometryKind == "ligament_bundle" ||
         def.geometryKind == "capsule")
            ? "linear/slightly oblique collagen bundles between attachment footprints"
            : "in-plane collagen sheet with compartment-specific fibre direction";
    def.passage = fasciaPassage(id);
    def.deformationBehavior =
        (def.classification == ConnectiveTissueClass::Ligament ||
         def.classification == ConnectiveTissueClass::JointCapsule)
            ? "two-bone attachment blending; tension-preserving stabilisation through joint rotation"
            : "bone-attached sheet with sliding/intermuscular constraint, thickness-preserving bending and joint-following deformation";
    def.curvature = (def.geometryKind == "sheet" ||
                     def.geometryKind == "aponeurosis" ||
                     def.geometryKind == "septum" ||
                     def.geometryKind == "retinaculum") ? 0.12f : 0.04f;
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

void addStructureBilateralExplicit(
    std::vector<FasciaDefinition>& out, const char* base, const char* display,
    AnatomicalLayer layer, CharacterRegion regionLeft,
    const std::array<glm::mat4, kCharacterBoneCount>& restWorld,
    CharacterBoneId boneALeft, const glm::vec3& pointAWorld,
    CharacterBoneId boneBLeft, const glm::vec3& pointBWorld,
    const std::vector<glm::vec3>& guides, float thickness, float width,
    float stiffness, bool wrapsJoint, const char* classificationName,
    const char* geometryKind, const char* passage, const char* muscles,
    float curvature) {
    ConnectiveTissueClass cls = ConnectiveTissueClass::FasciaDeep;
    if (std::string(classificationName) == "Ligament")
        cls = ConnectiveTissueClass::Ligament;
    else if (std::string(classificationName) == "Aponeurosis")
        cls = ConnectiveTissueClass::Aponeurosis;
    else if (std::string(classificationName) == "FasciaSuperficial")
        cls = ConnectiveTissueClass::FasciaSuperficial;
    else if (std::string(classificationName) == "IntermuscularSeptum")
        cls = ConnectiveTissueClass::IntermuscularSeptum;
    else if (std::string(classificationName) == "Retinaculum")
        cls = ConnectiveTissueClass::Retinaculum;
    else if (std::string(classificationName) == "JointCapsule")
        cls = ConnectiveTissueClass::JointCapsule;
    else if (std::string(classificationName) == "TendonSheath")
        cls = ConnectiveTissueClass::TendonSheath;
    std::vector<glm::vec3> leftPath;
    leftPath.push_back(pointAWorld);
    for (const glm::vec3& g : guides) leftPath.push_back(g);
    leftPath.push_back(pointBWorld);
    addOne(out, std::string("fascia.") + base + ".left",
           std::string(display) + " Left", layer, regionLeft, restWorld,
           boneALeft, pointAWorld, boneBLeft, pointBWorld, leftPath,
           thickness, width, stiffness, wrapsJoint);
    auto applyExplicit = [&](FasciaDefinition& def) {
        def.classification = cls;
        def.geometryKind = geometryKind;
        def.passage = passage;
        def.associatedMuscles = splitFasciaNames(muscles);
        def.curvature = curvature;
        def.attachmentDescription =
            std::string("attachment from ") +
            characterBoneDisplayName(def.boneA) + " to " +
            characterBoneDisplayName(def.boneB) + " (" + geometryKind + ")";
        def.fiberOrientation =
            cls == ConnectiveTissueClass::Ligament
                ? "parallel/oblique collagen bundles along the ligament vector"
                : "in-plane sheet fibres with regional orientation";
        def.deformationBehavior =
            cls == ConnectiveTissueClass::Ligament
                ? "two-bone attachment blending; stabilising tension across the joint"
                : "bone-attached connective sheet with joint-following deformation and sliding constraint";
    };
    if (!out.empty()) applyExplicit(out.back());
    std::vector<glm::vec3> rightPath;
    rightPath.reserve(leftPath.size());
    for (const glm::vec3& p : leftPath) rightPath.push_back(mirrorPoint(p));
    addOne(out, std::string("fascia.") + base + ".right",
           std::string(display) + " Right", layer, mirrorRegion(regionLeft),
           restWorld, mirrorBone(boneALeft), mirrorPoint(pointAWorld),
           mirrorBone(boneBLeft), mirrorPoint(pointBWorld), rightPath,
           thickness, width, stiffness, wrapsJoint);
    if (!out.empty()) applyExplicit(out.back());
}

void addStructureMidlineExplicit(
    std::vector<FasciaDefinition>& out, const char* id, const char* display,
    AnatomicalLayer layer, CharacterRegion region,
    const std::array<glm::mat4, kCharacterBoneCount>& restWorld,
    CharacterBoneId boneA, const glm::vec3& pointAWorld,
    CharacterBoneId boneB, const glm::vec3& pointBWorld,
    const std::vector<glm::vec3>& guides, float thickness, float width,
    float stiffness, bool wrapsJoint, const char* classificationName,
    const char* geometryKind, const char* passage, const char* muscles,
    float curvature) {
    ConnectiveTissueClass cls = ConnectiveTissueClass::Ligament;
    if (std::string(classificationName) == "Aponeurosis")
        cls = ConnectiveTissueClass::Aponeurosis;
    else if (std::string(classificationName) == "FasciaDeep")
        cls = ConnectiveTissueClass::FasciaDeep;
    else if (std::string(classificationName) == "FasciaSuperficial")
        cls = ConnectiveTissueClass::FasciaSuperficial;
    std::vector<glm::vec3> path;
    path.push_back(pointAWorld);
    for (const glm::vec3& g : guides) path.push_back(g);
    path.push_back(pointBWorld);
    addOne(out, id, display, layer, region, restWorld, boneA, pointAWorld,
           boneB, pointBWorld, path, thickness, width, stiffness, wrapsJoint);
    if (!out.empty()) {
        FasciaDefinition& def = out.back();
        def.classification = cls;
        def.geometryKind = geometryKind;
        def.side = "midline";
        def.passage = passage;
        def.associatedMuscles = splitFasciaNames(muscles);
        def.curvature = curvature;
        def.attachmentDescription =
            std::string("midline attachment spanning ") +
            characterBoneDisplayName(boneA) + " to " +
            characterBoneDisplayName(boneB) + " (" + geometryKind + ")";
        def.fiberOrientation =
            cls == ConnectiveTissueClass::Ligament
                ? "longitudinal ligament fibres along the vertebral / midline axis"
                : "in-plane aponeurotic fibres crossing the midline";
        def.deformationBehavior =
            cls == ConnectiveTissueClass::Ligament
                ? "multi-bone attachment blending across the articulated spine"
                : "broad sheet attached to skeleton/muscular aponeurosis; tension-preserving bending";
    }
}


void refineShoulderGirdleFascia(
    std::vector<FasciaDefinition>& out,
    const std::array<glm::mat4, kCharacterBoneCount>& restWorld,
    const CharacterShoulderGirdleLandmarks::Layout& layout) {
    using Side = CharacterShoulderGirdleLandmarks::Side;
    const auto sideFor = [&](const std::string& id) -> const Side& {
        const bool right = id.size() >= 7u &&
            id.compare(id.size() - 6u, 6u, ".right") == 0;
        return layout.sides[right ? 1u : 0u];
    };
    const auto pushOutside = [&](glm::vec3 p, const glm::vec3& center,
                                 float minRadius) {
        const glm::vec3 d = p - center;
        const float l = glm::length(d);
        if (l < 1.0e-6f) return center + glm::vec3(0.0f, 0.0f, minRadius);
        if (l < minRadius) return center + d * (minRadius / l);
        return p;
    };
    const auto setPath = [&](FasciaDefinition& d, const glm::vec3& A,
                             const glm::vec3& B,
                             const std::vector<glm::vec3>& guides) {
        d.pointALocal = toBoneLocal(restWorld, d.boneA, A);
        d.pointBLocal = toBoneLocal(restWorld, d.boneB, B);
        d.restPath.clear();
        d.restPath.push_back(A);
        for (const glm::vec3& g : guides) d.restPath.push_back(g);
        d.restPath.push_back(B);
    };
    const auto arcGuides = [&](const Side& s, const glm::vec3& A,
                               const glm::vec3& B, float clearance,
                               const glm::vec3& bulge) {
        std::vector<glm::vec3> g;
        const float minR = s.humeralHeadRadius + clearance * layout.base;
        for (float t : {0.33f, 0.66f}) {
            glm::vec3 p = glm::mix(A, B, t) + bulge *
                (std::sin(glm::pi<float>() * t) * layout.base);
            p = pushOutside(p, s.humeralHeadCenter, minR);
            g.push_back(p);
        }
        return g;
    };
    const float base = layout.base;
    for (FasciaDefinition& d : out) {
        if (d.layer != AnatomicalLayer::LigamentCapsule) continue;
        const std::string prefix = "fascia.";
        if (d.id.rfind(prefix, 0) != 0) continue;
        std::string baseId = d.id.substr(prefix.size());
        if (baseId.size() > 6u &&
            (baseId.compare(baseId.size() - 5u, 5u, ".left") == 0))
            baseId = baseId.substr(0, baseId.size() - 5u);
        else if (baseId.size() > 7u &&
                 baseId.compare(baseId.size() - 6u, 6u, ".right") == 0)
            baseId = baseId.substr(0, baseId.size() - 6u);
        const Side& s = sideFor(d.id);
        const glm::vec3 Hc = s.humeralHeadCenter;
        if (baseId == "shoulder_capsule") {
            const glm::vec3 A = s.glenoidPosteriorRim;
            const glm::vec3 B = Hc + glm::vec3(s.sx * 0.004f * base,
                                               -0.022f * base, 0.0f);
            setPath(d, A, B, arcGuides(s, A, B, 0.012f,
                                       -s.glenoidSide * 0.006f));
            d.width = 0.0070f;
            d.thickness = 0.0022f;
            d.geometryKind = "capsule";
            d.wrapsJoint = true;
        } else if (baseId == "glenohumeral_superior_ligament") {
            const glm::vec3 A = s.glenoidSuperiorRim;
            const glm::vec3 B = s.greaterTubercle +
                glm::vec3(0.0f, 0.006f * base, 0.0f);
            setPath(d, A, B, arcGuides(s, A, B, 0.010f,
                                       s.glenoidUp * 0.005f));
            d.width = 0.0068f;
            d.thickness = 0.0022f;
            d.geometryKind = "ligament_bundle";
        } else if (baseId == "glenohumeral_middle_ligament") {
            const glm::vec3 A = s.glenoidAnteriorRim;
            const glm::vec3 B = s.lesserTubercle;
            setPath(d, A, B, arcGuides(s, A, B, 0.010f,
                                       s.glenoidSide * 0.006f));
            d.width = 0.0072f;
            d.thickness = 0.0022f;
            d.geometryKind = "ligament_bundle";
        } else if (baseId == "glenohumeral_inferior_ligament") {
            const glm::vec3 A = s.glenoidInferiorRim;
            const glm::vec3 B = Hc + glm::vec3(s.sx * 0.004f * base,
                                               -0.022f * base, 0.0f);
            setPath(d, A, B, arcGuides(s, A, B, 0.012f,
                                       -s.glenoidUp * 0.006f));
            d.width = 0.0074f;
            d.thickness = 0.0022f;
            d.geometryKind = "ligament_bundle";
        } else if (baseId == "coracohumeral_ligament") {
            const glm::vec3 A = s.coracoidCoracoacromialAttachment;
            const glm::vec3 B = s.greaterTubercle +
                glm::vec3(0.0f, 0.007f * base, 0.0f);
            setPath(d, A, B, arcGuides(s, A, B, 0.010f,
                                       s.glenoidUp * 0.004f +
                                       s.glenoidSide * 0.004f));
            d.width = 0.0068f;
            d.thickness = 0.0022f;
            d.geometryKind = "ligament_bundle";
        } else if (baseId == "coracoacromial_ligament") {
            const glm::vec3 A = s.coracoidCoracoacromialAttachment;
            const glm::vec3 B = glm::mix(s.acromionCenter, s.acromionTip,
                                         0.68f);
            setPath(d, A, B, {glm::mix(A, B, 0.5f) +
                glm::vec3(0.0f, 0.007f * base, 0.003f * base)});
            d.width = 0.0072f;
            d.thickness = 0.0022f;
            d.geometryKind = "ligament_bundle";
        } else if (baseId == "coracoclavicular_conoid") {
            const glm::vec3 A = s.coracoidConoidAttachment;
            const glm::vec3 B = s.conoidTubercle;
            setPath(d, A, B, {glm::mix(A, B, 0.5f) +
                glm::vec3(0.0f, 0.002f * base, -0.005f * base)});
            d.width = 0.0070f;
            d.thickness = 0.0025f;
            d.geometryKind = "ligament_bundle";
        } else if (baseId == "coracoclavicular_trapezoid") {
            const glm::vec3 A = s.coracoidTrapezoidAttachment;
            const glm::vec3 B = s.trapezoidLineEnd;
            setPath(d, A, B, {glm::mix(A, B, 0.5f) +
                glm::vec3(0.0f, 0.002f * base, 0.004f * base)});
            d.width = 0.0082f;
            d.thickness = 0.0025f;
            d.geometryKind = "ligament_bundle";
        } else if (baseId == "acromioclavicular_ligament" ||
                   baseId == "acromioclavicular_inferior_ligament") {
            const bool inferior =
                baseId == "acromioclavicular_inferior_ligament";
            const float up = inferior ? -0.0010f : 0.0060f;
            const float guideUp = inferior ? -0.0065f : 0.0060f;
            const glm::vec3 A = s.acromionFacet +
                glm::vec3(0.0f, up * base, 0.0f);
            const glm::vec3 B = s.acromialFacet +
                glm::vec3(0.0f, up * 0.8f * base, 0.0f);
            const glm::vec3 mid = glm::mix(A, B, 0.5f);
            setPath(d, A, B,
                    {mid + glm::vec3(0.0f, guideUp * base, 0.0f)});
            d.width = 0.0056f;
            d.thickness = 0.0020f;
            d.geometryKind = "ligament_bundle";
        } else if (baseId == "sternoclavicular_anterior_ligament" ||
                   baseId == "sternoclavicular_posterior_ligament") {
            const bool anterior =
                baseId == "sternoclavicular_anterior_ligament";
            const float zs = anterior ? 0.0050f : -0.0050f;
            const float zg = anterior ? 0.0100f : -0.0100f;
            const glm::vec3 A = s.scManubriumFacet +
                glm::vec3(0.0f, 0.0f, zs * base);
            const glm::vec3 B = s.sternalFacet +
                glm::vec3(0.0f, 0.0f, zs * base);
            setPath(d, A, B, {glm::mix(A, B, 0.5f) +
                glm::vec3(0.0f, 0.0f, zg * base)});
            d.width = 0.0060f;
            d.thickness = 0.0020f;
            d.geometryKind = "ligament_bundle";
        } else if (baseId == "costoclavicular_ligament") {
            const glm::vec3 A = s.firstRibShaftContact;
            const glm::vec3 B = s.clavicleShaft[2] -
                glm::vec3(0.0f, s.clavicleThickness[2] * 0.55f, 0.0f);
            setPath(d, A, B, {glm::mix(A, B, 0.5f) +
                glm::vec3(s.sx * 0.003f * base, 0.0f, 0.005f * base)});
            d.width = 0.0080f;
            d.thickness = 0.0024f;
            d.geometryKind = "ligament_bundle";
        } else if (baseId == "interclavicular_ligament") {
            const glm::vec3 A = glm::vec3(
                s.sx * layout.manubriumHalfW * 0.42f,
                layout.manubriumTop - 0.0025f * base,
                layout.sternumZ + 0.0015f * base);
            const glm::vec3 B = s.sternalEnd +
                glm::vec3(-s.sx * 0.006f * base, 0.006f * base,
                          0.001f * base);
            setPath(d, A, B, {glm::mix(A, B, 0.5f) +
                glm::vec3(0.0f, 0.006f * base, 0.002f * base)});
            d.width = 0.0070f;
            d.thickness = 0.0022f;
            d.geometryKind = "ligament_bundle";
        } else if (baseId == "superior_transverse_scapular_ligament") {
            const glm::vec3 A = s.superiorBorderMid;
            const glm::vec3 B = s.superiorBorderLateral;
            setPath(d, A, B, {s.suprascapularNotch +
                glm::vec3(0.0f, 0.006f * base, 0.001f * base)});
            d.width = 0.0060f;
            d.thickness = 0.0020f;
            d.geometryKind = "ligament_bundle";
        }
    }
}
void refineUpperLimbFascia(
    std::vector<FasciaDefinition>& out,
    const std::array<glm::mat4, kCharacterBoneCount>& restWorld,
    const CharacterUpperLimbLandmarks::Layout& layout) {
    const auto sideFor = [&](const std::string& id)
        -> const CharacterUpperLimbLandmarks::Side& {
        const bool right = id.size() >= 7u &&
            id.compare(id.size() - 6u, 6u, ".right") == 0;
        return layout.sides[right ? 1u : 0u];
    };
    const auto setPath = [&](FasciaDefinition& d, const glm::vec3& A,
                             const glm::vec3& B,
                             const std::vector<glm::vec3>& guides) {
        d.pointALocal = toBoneLocal(restWorld, d.boneA, A);
        d.pointBLocal = toBoneLocal(restWorld, d.boneB, B);
        d.restPath.clear();
        d.restPath.push_back(A);
        for (const glm::vec3& g : guides) d.restPath.push_back(g);
        d.restPath.push_back(B);
    };
    const float b = layout.base;
    for (FasciaDefinition& d : out) {
        const std::string prefix = "fascia.";
        if (d.id.rfind(prefix, 0) != 0) continue;
        std::string baseId = d.id.substr(prefix.size());
        if (baseId.size() > 5u &&
            baseId.compare(baseId.size() - 5u, 5u, ".left") == 0)
            baseId = baseId.substr(0, baseId.size() - 5u);
        else if (baseId.size() > 6u &&
                 baseId.compare(baseId.size() - 6u, 6u, ".right") == 0)
            baseId = baseId.substr(0, baseId.size() - 6u);
        const auto& s = sideFor(d.id);
        const float sx = s.sx;
        if (baseId == "palmar_aponeurosis") {
            const glm::vec3 A = s.palmarAponeurosisProximal;
            const glm::vec3 B = s.palmarAponeurosisDistal;
            const glm::vec3 mid = glm::mix(A, B, 0.52f) +
                glm::vec3(0.0f, 0.0f, 0.0035f * b);
            setPath(d, A, B, {glm::mix(A, B, 0.28f), mid,
                              glm::mix(A, B, 0.78f)});
            d.width = 0.0320f; d.thickness = 0.0016f;
            d.geometryKind = "aponeurosis";
        } else if (baseId == "flexor_retinaculum") {
            const glm::vec3 A = s.flexorRetinaculumRadial;
            const glm::vec3 B = s.flexorRetinaculumUlnar;
            const glm::vec3 arch = glm::mix(A, B, 0.5f) +
                glm::vec3(0.0f, 0.0f, 0.0040f * b);
            setPath(d, A, B, {glm::mix(A, arch, 0.5f),
                              arch + glm::vec3(0.0f, 0.0f, 0.0030f * b),
                              glm::mix(arch, B, 0.5f)});
            d.width = 0.0140f; d.thickness = 0.0024f;
            d.geometryKind = "retinaculum";
            d.passage = "carpal tunnel";
            d.wrapsJoint = false;
        } else if (baseId == "extensor_retinaculum") {
            const glm::vec3 A = s.extensorRetinaculumRadial;
            const glm::vec3 B = s.extensorRetinaculumUlnar;
            const glm::vec3 arch = glm::mix(A, B, 0.5f) +
                glm::vec3(0.0f, 0.0f, -0.0045f * b);
            setPath(d, A, B, {glm::mix(A, arch, 0.5f), arch,
                              glm::mix(arch, B, 0.5f)});
            d.width = 0.0140f; d.thickness = 0.0020f;
            d.geometryKind = "retinaculum";
            d.passage = "wrist extensor compartment";
        } else if (baseId == "tendon_sheath_carpal") {
            const glm::vec3 A = s.carpalTunnelCenter +
                glm::vec3(0.0f, 0.0180f * b, 0.0020f * b);
            const glm::vec3 B = s.carpalTunnelCenter +
                glm::vec3(0.0060f * sx * b, -0.0180f * b, 0.0045f * b);
            setPath(d, A, B, {s.carpalTunnelCenter +
                              glm::vec3(0.0020f * sx * b, 0.0f, 0.0060f * b)});
            d.width = 0.0180f; d.thickness = 0.0040f;
            d.geometryKind = "sheath";
        } else if (baseId == "bicipital_aponeurosis") {
            const glm::vec3 A = s.radialTuberosity +
                glm::vec3(0.0f, 0.010f * b, 0.004f * b);
            const glm::vec3 B = s.ulnarShaft[2] +
                glm::vec3(sx * 0.003f * b, -0.030f * b, 0.012f * b);
            setPath(d, A, B, {glm::mix(A, B, 0.5f) +
                              glm::vec3(0.0f, 0.0f, 0.010f * b)});
            d.width = 0.0180f; d.thickness = 0.0016f;
            d.geometryKind = "aponeurosis";
        } else if (baseId == "superficial_fascia_arm") {
            const glm::vec3 A = s.humeralHeadCenter +
                glm::vec3(sx * 0.010f * b, -0.025f * b, 0.004f * b);
            const glm::vec3 B = s.elbowCenter +
                glm::vec3(sx * 0.010f * b, 0.025f * b, 0.004f * b);
            setPath(d, A, B, {glm::mix(A, B, 0.5f) +
                              glm::vec3(sx * 0.014f * b, 0.0f, 0.012f * b)});
            d.width = 0.0400f; d.thickness = 0.0016f;
        } else if (baseId == "superficial_fascia_forearm" ||
                   baseId == "antebrachial_fascia") {
            const glm::vec3 A = s.elbowCenter +
                glm::vec3(sx * 0.004f * b, -0.030f * b, 0.0f);
            const glm::vec3 B = s.wristCenter +
                glm::vec3(sx * 0.002f * b, 0.020f * b, 0.0f);
            setPath(d, A, B, {glm::mix(A, B, 0.35f) +
                              glm::vec3(sx * 0.008f * b, 0.0f, 0.006f * b),
                              glm::mix(A, B, 0.70f) +
                              glm::vec3(sx * 0.004f * b, 0.0f, 0.004f * b)});
            d.width = 0.0460f; d.thickness = 0.0014f;
            d.geometryKind = baseId == "antebrachial_fascia"
                ? "sheet" : "sheet";
        } else if (baseId == "superficial_fascia_hand") {
            const glm::vec3 A = s.palmCenter +
                glm::vec3(0.0f, 0.022f * b, 0.006f * b);
            const glm::vec3 B = s.digits[2].mcp +
                glm::vec3(0.0f, -0.006f * b, 0.005f * b);
            setPath(d, A, B, {glm::mix(A, B, 0.5f) +
                              glm::vec3(0.0f, 0.0f, 0.005f * b)});
            d.width = 0.0380f; d.thickness = 0.0012f;
        } else if (baseId == "dorsal_hand_fascia") {
            const glm::vec3 A = s.dorsalHandCenter +
                glm::vec3(0.0f, 0.020f * b, -0.006f * b);
            const glm::vec3 B = s.digits[2].mcp +
                glm::vec3(0.0f, -0.004f * b, -0.005f * b);
            setPath(d, A, B, {glm::mix(A, B, 0.5f) +
                              glm::vec3(0.0f, 0.0f, -0.005f * b)});
            d.width = 0.0400f; d.thickness = 0.0012f;
        } else if (baseId == "elbow_capsule") {
            const glm::vec3 A = glm::mix(s.medialEpicondyle, s.trochlea, 0.55f) +
                glm::vec3(0.0f, -0.004f * b, 0.0f);
            const glm::vec3 B = glm::mix(s.lateralEpicondyle, s.capitulum, 0.50f) +
                glm::vec3(0.0f, -0.004f * b, 0.0f);
            const glm::vec3 back = glm::mix(s.ulnarOlecranon, s.capitulum, 0.35f) +
                glm::vec3(0.0f, 0.010f * b, -0.010f * b);
            const glm::vec3 front = glm::mix(s.ulnarCoronoid, s.radialHead, 0.5f) +
                glm::vec3(0.0f, 0.004f * b, 0.010f * b);
            setPath(d, A, B, {front, back});
            d.width = 0.0350f; d.thickness = 0.0024f;
            d.geometryKind = "capsule";
        } else if (baseId == "wrist_capsule") {
            const glm::vec3 A = s.radiocarpalJointCenter +
                glm::vec3(-sx * 0.012f * b, 0.004f * b, 0.008f * b);
            const glm::vec3 B = s.radiocarpalJointCenter +
                glm::vec3(sx * 0.012f * b, -0.004f * b, -0.006f * b);
            setPath(d, A, B, {s.radiocarpalJointCenter +
                              glm::vec3(0.0f, 0.0f, -0.010f * b),
                              s.radiocarpalJointCenter +
                              glm::vec3(0.0f, 0.0f, 0.012f * b)});
            d.width = 0.0300f; d.thickness = 0.0022f;
            d.geometryKind = "capsule";
        } else if (baseId == "ulnar_collateral_anterior_ligament") {
            const glm::vec3 A = s.medialEpicondyle +
                glm::vec3(0.0f, -0.004f * b, 0.004f * b);
            const glm::vec3 B = s.ulnarCoronoid +
                glm::vec3(sx * 0.002f * b, -0.002f * b, 0.002f * b);
            setPath(d, A, B, {glm::mix(A, B, 0.5f) +
                              glm::vec3(-sx * 0.004f * b, 0.0f, 0.006f * b)});
            d.width = 0.0070f; d.thickness = 0.0018f;
            d.geometryKind = "ligament_bundle";
        } else if (baseId == "ulnar_collateral_posterior_ligament") {
            const glm::vec3 A = s.medialEpicondyle +
                glm::vec3(0.0f, 0.002f * b, -0.002f * b);
            const glm::vec3 B = s.ulnarOlecranon +
                glm::vec3(sx * 0.004f * b, -0.004f * b, 0.004f * b);
            setPath(d, A, B, {glm::mix(A, B, 0.5f) +
                              glm::vec3(-sx * 0.005f * b, 0.0f, -0.004f * b)});
            d.width = 0.0075f; d.thickness = 0.0018f;
            d.geometryKind = "ligament_bundle";
        } else if (baseId == "radial_collateral_ligament") {
            const glm::vec3 A = s.lateralEpicondyle +
                glm::vec3(0.0f, -0.004f * b, 0.002f * b);
            const glm::vec3 B = s.radialHead +
                glm::vec3(sx * 0.008f * b, 0.002f * b, 0.002f * b);
            setPath(d, A, B, {glm::mix(A, B, 0.5f) +
                              glm::vec3(sx * 0.006f * b, 0.0f, 0.004f * b)});
            d.width = 0.0070f; d.thickness = 0.0018f;
            d.geometryKind = "ligament_bundle";
        } else if (baseId == "annular_radius_ligament") {
            const glm::vec3 center = s.radialHead;
            const glm::vec3 A = center +
                glm::vec3(-sx * 0.005f * b, 0.0f, 0.0095f * b);
            const glm::vec3 B = center +
                glm::vec3(-sx * 0.005f * b, 0.0f, -0.0095f * b);
            setPath(d, A, B, {center + glm::vec3(-sx * 0.011f * b, 0.0f, 0.0f),
                              center + glm::vec3(-sx * 0.006f * b, 0.0f, 0.007f * b)});
            d.width = 0.0080f; d.thickness = 0.0022f;
            d.geometryKind = "ligament_bundle";
            d.wrapsJoint = true;
        } else if (baseId == "quadrate_ligament") {
            const glm::vec3 A = s.radialDistalExpansion +
                glm::vec3(-sx * 0.005f * b, 0.002f * b, 0.0f);
            const glm::vec3 B = s.ulnarDistalHead +
                glm::vec3(sx * 0.006f * b, 0.002f * b, 0.0f);
            setPath(d, A, B, {s.distalRadioulnarCenter +
                              glm::vec3(0.0f, 0.002f * b, 0.0f)});
            d.width = 0.0080f; d.thickness = 0.0018f;
            d.geometryKind = "ligament_bundle";
        } else if (baseId == "interosseous_membrane_forearm") {
            const glm::vec3 A = s.radialShaft[1] +
                glm::vec3(-sx * 0.005f * b, 0.0f, 0.0f);
            const glm::vec3 B = s.ulnarShaft[4] +
                glm::vec3(sx * 0.005f * b, 0.0f, 0.0f);
            const glm::vec3 midA = s.radialInterosseousBorder;
            const glm::vec3 midB = s.ulnarInterosseousBorder;
            setPath(d, A, B, {glm::mix(A, midB, 0.35f),
                              glm::mix(midA, B, 0.55f)});
            d.width = 0.0280f; d.thickness = 0.0014f;
            d.geometryKind = "membrane";
            d.classification = ConnectiveTissueClass::Ligament;
        } else if (baseId == "radiocarpal_palmar_ligament" ||
                   baseId == "radiocarpal_dorsal_ligament") {
            const bool palmar = baseId == "radiocarpal_palmar_ligament";
            const float z = palmar ? 0.006f * b : -0.006f * b;
            const glm::vec3 A = s.radiocarpalSurface +
                glm::vec3(sx * 0.006f * b, 0.004f * b, z);
            const glm::vec3 B = (palmar ? glm::mix(s.scaphoidTubercle,
                s.carpalCenters[1], 0.55f)
                : glm::mix(s.carpalCenters[0], s.carpalCenters[2], 0.55f)) +
                glm::vec3(0.0f, 0.004f * b, z * 0.6f);
            setPath(d, A, B, {glm::mix(A, B, 0.5f) +
                              glm::vec3(sx * 0.004f * b, 0.0f, z)});
            d.width = 0.0120f; d.thickness = 0.0019f;
            d.geometryKind = "ligament_bundle";
        } else if (baseId == "intercarpal_dorsal_ligament" ||
                   baseId == "intercarpal_palmar_ligament") {
            const bool palmar = baseId == "intercarpal_palmar_ligament";
            const float z = palmar ? 0.006f * b : -0.006f * b;
            const glm::vec3 A = glm::mix(s.carpalCenters[0],
                                         s.carpalCenters[2], 0.35f) +
                glm::vec3(0.0f, 0.003f * b, z * 0.7f);
            const glm::vec3 B = glm::mix(s.carpalCenters[4],
                                         s.carpalCenters[7], 0.55f) +
                glm::vec3(0.0f, -0.003f * b, z * 0.7f);
            setPath(d, A, B, {s.midcarpalJointCenter +
                              glm::vec3(0.0f, 0.0f, z)});
            d.width = 0.0100f; d.thickness = 0.0017f;
            d.geometryKind = "ligament_bundle";
        } else if (baseId == "radial_collateral_wrist_ligament") {
            const glm::vec3 A = s.radialStyloid +
                glm::vec3(0.0f, 0.004f * b, 0.0f);
            const glm::vec3 B = s.scaphoidTubercle +
                glm::vec3(sx * 0.002f * b, 0.0f, 0.002f * b);
            setPath(d, A, B, {glm::mix(A, B, 0.5f) +
                              glm::vec3(sx * 0.004f * b, 0.0f, 0.002f * b)});
            d.width = 0.0060f; d.thickness = 0.0016f;
            d.geometryKind = "ligament_bundle";
        } else if (baseId == "ulnar_collateral_wrist_ligament") {
            const glm::vec3 A = s.ulnarStyloid +
                glm::vec3(0.0f, 0.003f * b, 0.0f);
            const glm::vec3 B = glm::mix(s.carpalCenters[2],
                                         s.pisiformCenter, 0.45f) +
                glm::vec3(0.0f, 0.002f * b, 0.0f);
            setPath(d, A, B, {glm::mix(A, B, 0.5f) +
                              glm::vec3(-sx * 0.004f * b, 0.0f, 0.0f)});
            d.width = 0.0060f; d.thickness = 0.0016f;
            d.geometryKind = "ligament_bundle";
        } else if (baseId == "scapholunate_interosseous_ligament") {
            const glm::vec3 A = s.carpalCenters[0] +
                glm::vec3(-sx * 0.004f * b, 0.0f, 0.001f * b);
            const glm::vec3 B = s.carpalCenters[1] +
                glm::vec3(sx * 0.004f * b, 0.0f, 0.001f * b);
            setPath(d, A, B, {glm::mix(A, B, 0.5f) +
                              glm::vec3(0.0f, 0.002f * b, 0.002f * b)});
            d.width = 0.0070f; d.thickness = 0.0018f;
            d.geometryKind = "ligament_bundle";
        } else if (baseId == "lunotriquetral_interosseous_ligament") {
            const glm::vec3 A = s.carpalCenters[1] +
                glm::vec3(-sx * 0.004f * b, 0.0f, 0.001f * b);
            const glm::vec3 B = s.carpalCenters[2] +
                glm::vec3(sx * 0.004f * b, 0.0f, 0.001f * b);
            setPath(d, A, B, {glm::mix(A, B, 0.5f) +
                              glm::vec3(0.0f, 0.0f, 0.002f * b)});
            d.width = 0.0060f; d.thickness = 0.0016f;
            d.geometryKind = "ligament_bundle";
        } else if (baseId == "tfcc_disc_ligament") {
            const glm::vec3 A = s.radialUlnarNotch +
                glm::vec3(sx * 0.002f * b, 0.002f * b, 0.0f);
            const glm::vec3 B = s.ulnarStyloid +
                glm::vec3(sx * 0.002f * b, 0.004f * b, -0.002f * b);
            setPath(d, A, B, {s.distalRadioulnarCenter +
                              glm::vec3(0.0f, 0.003f * b, 0.002f * b)});
            d.width = 0.0110f; d.thickness = 0.0022f;
            d.geometryKind = "ligament_bundle";
        } else if (baseId == "carpometacarpal_ligament") {
            const glm::vec3 A = s.carpalCenters[5] +
                glm::vec3(sx * 0.003f * b, -0.003f * b, 0.0f);
            const glm::vec3 B = s.digits[1].metacarpalBaseCenter +
                glm::vec3(-sx * 0.003f * b, 0.002f * b, 0.0f);
            setPath(d, A, B, {glm::mix(A, B, 0.5f) +
                              glm::vec3(0.0f, 0.002f * b, 0.003f * b)});
            d.width = 0.0110f; d.thickness = 0.0018f;
            d.geometryKind = "ligament_bundle";
        }
    }
}

void refineLowerLimbFascia(
    std::vector<FasciaDefinition>& out,
    const std::array<glm::mat4, kCharacterBoneCount>& restWorld,
    const CharacterLowerLimbLandmarks::Layout& layout) {
    const auto sideFor = [&](const std::string& id)
        -> const CharacterLowerLimbLandmarks::Side& {
        const bool right = id.size() >= 7u &&
            id.compare(id.size() - 6u, 6u, ".right") == 0;
        return layout.sides[right ? 1u : 0u];
    };
    const auto setPath = [&](FasciaDefinition& d, const glm::vec3& A,
                             const glm::vec3& B,
                             const std::vector<glm::vec3>& guides) {
        d.pointALocal = toBoneLocal(restWorld, d.boneA, A);
        d.pointBLocal = toBoneLocal(restWorld, d.boneB, B);
        d.restPath.clear();
        d.restPath.push_back(A);
        for (const auto& g : guides) d.restPath.push_back(g);
        d.restPath.push_back(B);
    };
    const float b = layout.base;
    for (FasciaDefinition& d : out) {
        const std::string prefix = "fascia.";
        if (d.id.rfind(prefix, 0) != 0) continue;
        std::string baseId = d.id.substr(prefix.size());
        if (baseId.size() > 5u &&
            baseId.compare(baseId.size() - 5u, 5u, ".left") == 0)
            baseId = baseId.substr(0, baseId.size() - 5u);
        else if (baseId.size() > 6u &&
                 baseId.compare(baseId.size() - 6u, 6u, ".right") == 0)
            baseId = baseId.substr(0, baseId.size() - 6u);
        const auto& s = sideFor(d.id);
        const float sx = s.sx;
        if (baseId == "iliofemoral_ligament") {
            const glm::vec3 A = s.iliofemoralOrigin;
            const glm::vec3 B = s.iliofemoralInsertion;
            setPath(d, A, B, {glm::mix(A, B, 0.45f) + glm::vec3(sx * 0.006f * b, 0.0f, 0.008f * b),
                              glm::mix(A, B, 0.78f) + glm::vec3(sx * 0.003f * b, 0.0f, 0.004f * b)});
            d.width = 0.0160f; d.thickness = 0.0028f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "pubofemoral_ligament") {
            const glm::vec3 A = s.pubofemoralOrigin;
            const glm::vec3 B = s.pubofemoralInsertion;
            setPath(d, A, B, {glm::mix(A, B, 0.5f) + glm::vec3(0.0f, 0.0f, 0.007f * b)});
            d.width = 0.0140f; d.thickness = 0.0024f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "ischiofemoral_ligament") {
            const glm::vec3 A = s.ischiofemoralOrigin;
            const glm::vec3 B = s.ischiofemoralInsertion;
            setPath(d, A, B, {glm::mix(A, B, 0.5f) + glm::vec3(-sx * 0.004f * b, 0.0f, -0.006f * b)});
            d.width = 0.0150f; d.thickness = 0.0024f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "ligamentum_teres_femur") {
            const glm::vec3 A = s.ligamentumTeresInsertion;
            const glm::vec3 B = s.ligamentumTeresOrigin;
            setPath(d, A, B, {glm::mix(A, B, 0.55f)});
            d.width = 0.0080f; d.thickness = 0.0016f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "transverse_acetabular_ligament") {
            const glm::vec3 A = s.ligamentumTeresInsertion;
            const glm::vec3 B = s.acetabularLabrumCenter;
            setPath(d, A, B, {s.hipCapsuleCenter});
            d.width = 0.0090f; d.thickness = 0.0020f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "hip_capsule") {
            const glm::vec3 A = s.iliofemoralOrigin;
            const glm::vec3 B = s.iliofemoralInsertion;
            setPath(d, A, B, {s.hipCapsuleCenter, s.ischiofemoralOrigin,
                              s.intertrochantericCrestEnd});
            d.width = 0.0360f; d.thickness = 0.0026f; d.geometryKind = "capsule";
        } else if (baseId == "patellar_ligament") {
            const glm::vec3 A = s.patellarLigamentOrigin;
            const glm::vec3 B = s.patellarLigamentInsertion;
            setPath(d, A, B, {glm::mix(A, B, 0.5f) + glm::vec3(0.0f, 0.0f, 0.003f * b)});
            d.width = 0.0240f; d.thickness = 0.0030f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "anterior_cruciate_ligament") {
            const glm::vec3 A = s.aclOrigin;
            const glm::vec3 B = s.aclInsertion;
            setPath(d, A, B, {glm::mix(A, B, 0.5f)});
            d.width = 0.0100f; d.thickness = 0.0022f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "posterior_cruciate_ligament") {
            const glm::vec3 A = s.pclOrigin;
            const glm::vec3 B = s.pclInsertion;
            setPath(d, A, B, {glm::mix(A, B, 0.5f)});
            d.width = 0.0110f; d.thickness = 0.0024f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "medial_collateral_ligament") {
            setPath(d, s.mclOrigin, s.mclInsertion,
                    {glm::mix(s.mclOrigin, s.mclInsertion, 0.5f) +
                     glm::vec3(-sx * 0.004f * b, 0.0f, 0.002f * b)});
            d.width = 0.0110f; d.thickness = 0.0022f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "lateral_collateral_ligament") {
            setPath(d, s.lclOrigin, s.lclInsertion,
                    {glm::mix(s.lclOrigin, s.lclInsertion, 0.5f) +
                     glm::vec3(sx * 0.004f * b, 0.0f, 0.0f)});
            d.width = 0.0090f; d.thickness = 0.0020f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "medial_patellar_retinaculum") {
            setPath(d, s.medialRetinaculumStart, s.medialRetinaculumEnd,
                    {glm::mix(s.medialRetinaculumStart, s.medialRetinaculumEnd, 0.5f) +
                     glm::vec3(0.0f, 0.0f, 0.004f * b)});
            d.width = 0.0180f; d.thickness = 0.0018f; d.geometryKind = "retinaculum";
        } else if (baseId == "lateral_patellar_retinaculum") {
            setPath(d, s.lateralRetinaculumStart, s.lateralRetinaculumEnd,
                    {glm::mix(s.lateralRetinaculumStart, s.lateralRetinaculumEnd, 0.5f) +
                     glm::vec3(0.0f, 0.0f, 0.004f * b)});
            d.width = 0.0180f; d.thickness = 0.0018f; d.geometryKind = "retinaculum";
        } else if (baseId == "oblique_popliteal_ligament") {
            setPath(d, s.semimembranosusInsertion, s.lateralCondyle,
                    {glm::mix(s.semimembranosusInsertion, s.lateralCondyle, 0.5f) +
                     glm::vec3(0.0f, 0.0f, -0.008f * b)});
            d.width = 0.0160f; d.thickness = 0.0020f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "arcuate_popliteal_ligament") {
            setPath(d, s.fibularApex, s.lateralEpicondyle,
                    {glm::mix(s.fibularApex, s.lateralEpicondyle, 0.5f) +
                     glm::vec3(0.0f, 0.0f, -0.006f * b)});
            d.width = 0.0140f; d.thickness = 0.0018f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "transverse_knee_ligament") {
            setPath(d, s.medialMeniscusAnteriorRoot, s.lateralMeniscusAnteriorRoot,
                    {glm::mix(s.medialMeniscusAnteriorRoot, s.lateralMeniscusAnteriorRoot, 0.5f)});
            d.width = 0.0100f; d.thickness = 0.0015f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "medial_meniscus_anterior_attachment") {
            setPath(d, s.medialMeniscusCenter, s.medialMeniscusAnteriorRoot, {glm::mix(s.medialMeniscusCenter, s.medialMeniscusAnteriorRoot, 0.5f)});
            d.width = 0.0080f; d.thickness = 0.0014f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "medial_meniscus_posterior_attachment") {
            setPath(d, s.medialMeniscusCenter, s.medialMeniscusPosteriorRoot, {glm::mix(s.medialMeniscusCenter, s.medialMeniscusPosteriorRoot, 0.5f)});
            d.width = 0.0080f; d.thickness = 0.0014f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "lateral_meniscus_anterior_attachment") {
            setPath(d, s.lateralMeniscusCenter, s.lateralMeniscusAnteriorRoot, {glm::mix(s.lateralMeniscusCenter, s.lateralMeniscusAnteriorRoot, 0.5f)});
            d.width = 0.0080f; d.thickness = 0.0014f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "lateral_meniscus_posterior_attachment") {
            setPath(d, s.lateralMeniscusCenter, s.lateralMeniscusPosteriorRoot, {glm::mix(s.lateralMeniscusCenter, s.lateralMeniscusPosteriorRoot, 0.5f)});
            d.width = 0.0080f; d.thickness = 0.0014f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "meniscofemoral_ligament") {
            setPath(d, s.lateralMeniscusPosteriorRoot, s.medialCondyle,
                    {glm::mix(s.lateralMeniscusPosteriorRoot, s.medialCondyle, 0.5f)});
            d.width = 0.0080f; d.thickness = 0.0014f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "knee_capsule") {
            setPath(d, s.kneeCapsuleCenter + glm::vec3(-sx * 0.024f * b, 0.0f, 0.0f),
                    s.kneeCapsuleCenter + glm::vec3(sx * 0.024f * b, 0.0f, 0.0f),
                    {s.kneeCapsuleCenter + glm::vec3(0.0f, 0.0f, 0.022f * b),
                     s.kneeCapsuleCenter + glm::vec3(0.0f, 0.0f, -0.020f * b)});
            d.width = 0.0360f; d.thickness = 0.0022f; d.geometryKind = "capsule";
        } else if (baseId == "tibionavicular_ligament") {
            setPath(d, s.deltoidOrigin, s.deltoidNavicularInsertion,
                    {glm::mix(s.deltoidOrigin, s.deltoidNavicularInsertion, 0.5f) +
                     glm::vec3(0.0f, -0.006f * b, 0.004f * b)});
            d.width = 0.0100f; d.thickness = 0.0018f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "tibiocalcaneal_ligament") {
            setPath(d, s.deltoidOrigin, s.deltoidCalcanealInsertion,
                    {glm::mix(s.deltoidOrigin, s.deltoidCalcanealInsertion, 0.5f) +
                     glm::vec3(-sx * 0.004f * b, 0.0f, 0.0f)});
            d.width = 0.0100f; d.thickness = 0.0018f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "anterior_tibiotalar_ligament") {
            setPath(d, s.medialMalleolus + glm::vec3(0.0f, -0.002f * b, 0.006f * b),
                    s.talusNeck + glm::vec3(-sx * 0.004f * b, 0.002f * b, 0.0f),
                    {glm::mix(s.medialMalleolus, s.talusNeck, 0.5f) + glm::vec3(0.0f, 0.0f, 0.002f * b)});
            d.width = 0.0090f; d.thickness = 0.0016f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "posterior_tibiotalar_ligament") {
            setPath(d, s.medialMalleolus + glm::vec3(0.0f, -0.002f * b, -0.006f * b),
                    s.talusPosteriorFacet,
                    {glm::mix(s.medialMalleolus, s.talusPosteriorFacet, 0.5f) + glm::vec3(0.0f, 0.0f, -0.004f * b)});
            d.width = 0.0090f; d.thickness = 0.0016f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "anterior_talofibular_ligament") {
            setPath(d, s.atflOrigin, s.atflInsertion,
                    {glm::mix(s.atflOrigin, s.atflInsertion, 0.5f) + glm::vec3(0.0f, 0.0f, 0.002f * b)});
            d.width = 0.0080f; d.thickness = 0.0016f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "posterior_talofibular_ligament") {
            setPath(d, s.ptflOrigin, s.ptflInsertion,
                    {glm::mix(s.ptflOrigin, s.ptflInsertion, 0.5f) + glm::vec3(0.0f, 0.0f, -0.002f * b)});
            d.width = 0.0080f; d.thickness = 0.0016f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "calcaneofibular_ligament") {
            setPath(d, s.cflOrigin, s.cflInsertion,
                    {glm::mix(s.cflOrigin, s.cflInsertion, 0.5f) + glm::vec3(sx * 0.002f * b, 0.0f, 0.0f)});
            d.width = 0.0080f; d.thickness = 0.0016f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "anterior_tibiofibular_syndesmosis") {
            setPath(d, s.syndesmosisAnteriorOrigin, s.syndesmosisAnteriorInsertion,
                    {glm::mix(s.syndesmosisAnteriorOrigin, s.syndesmosisAnteriorInsertion, 0.5f)});
            d.width = 0.0120f; d.thickness = 0.0020f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "posterior_tibiofibular_syndesmosis") {
            setPath(d, s.syndesmosisPosteriorOrigin, s.syndesmosisPosteriorInsertion,
                    {glm::mix(s.syndesmosisPosteriorOrigin, s.syndesmosisPosteriorInsertion, 0.5f)});
            d.width = 0.0120f; d.thickness = 0.0020f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "interosseous_membrane_leg") {
            setPath(d, s.interosseousMembraneDistal + glm::vec3(0.0f, 0.0f, -0.006f * b),
                    s.interosseousMembraneMid + glm::vec3(0.0f, 0.0f, -0.004f * b),
                    {glm::mix(s.interosseousMembraneDistal, s.interosseousMembraneMid, 0.5f) +
                     glm::vec3(-sx * 0.004f * b, 0.0f, 0.0f)});
            d.width = 0.0220f; d.thickness = 0.0014f; d.geometryKind = "membrane";
        } else if (baseId == "spring_ligament") {
            setPath(d, s.springOrigin, s.springInsertion,
                    {glm::mix(s.springOrigin, s.springInsertion, 0.5f) +
                     glm::vec3(0.0f, -0.006f * b, 0.0f)});
            d.width = 0.0140f; d.thickness = 0.0018f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "long_plantar_ligament") {
            setPath(d, s.longPlantarOrigin, s.longPlantarInsertion,
                    {glm::mix(s.longPlantarOrigin, s.longPlantarInsertion, 0.55f) +
                     glm::vec3(0.0f, -0.004f * b, 0.0f)});
            d.width = 0.0140f; d.thickness = 0.0018f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "short_plantar_ligament") {
            setPath(d, s.shortPlantarOrigin, s.shortPlantarInsertion,
                    {glm::mix(s.shortPlantarOrigin, s.shortPlantarInsertion, 0.5f) +
                     glm::vec3(0.0f, -0.002f * b, 0.0f)});
            d.width = 0.0130f; d.thickness = 0.0016f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "talocalcaneal_interosseous_ligament") {
            setPath(d, s.talusCalcanealFacet, s.calcanealPosteriorFacet,
                    {glm::mix(s.talusCalcanealFacet, s.calcanealPosteriorFacet, 0.5f)});
            d.width = 0.0100f; d.thickness = 0.0016f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "dorsal_talonavicular_ligament") {
            setPath(d, s.talusHead, s.navicularProximalFacet,
                    {glm::mix(s.talusHead, s.navicularProximalFacet, 0.5f) +
                     glm::vec3(0.0f, 0.004f * b, 0.0f)});
            d.width = 0.0100f; d.thickness = 0.0014f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "dorsal_calcaneocuboid_ligament") {
            setPath(d, s.calcanealCuboidFacet, s.cuboidBody,
                    {glm::mix(s.calcanealCuboidFacet, s.cuboidBody, 0.5f) +
                     glm::vec3(0.0f, 0.004f * b, 0.0f)});
            d.width = 0.0100f; d.thickness = 0.0014f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "lisfranc_ligament") {
            setPath(d, s.medialCuneiformDistalFacet, s.metatarsalBases[1],
                    {glm::mix(s.medialCuneiformDistalFacet, s.metatarsalBases[1], 0.5f) +
                     glm::vec3(0.0f, -0.002f * b, 0.002f * b)});
            d.width = 0.0080f; d.thickness = 0.0014f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "plantar_tarsometatarsal_ligament") {
            setPath(d, s.cuboidPlantarRidge, s.metatarsalBases[4],
                    {glm::mix(s.cuboidPlantarRidge, s.metatarsalBases[4], 0.5f) +
                     glm::vec3(0.0f, -0.002f * b, 0.0f)});
            d.width = 0.0100f; d.thickness = 0.0014f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "deep_transverse_metatarsal_ligament") {
            setPath(d, s.metatarsalHeads[1], s.metatarsalHeads[2],
                    {glm::mix(s.metatarsalHeads[1], s.metatarsalHeads[2], 0.5f) +
                     glm::vec3(0.0f, -0.004f * b, 0.0f)});
            d.width = 0.0080f; d.thickness = 0.0012f; d.geometryKind = "ligament_bundle";
        } else if (baseId == "metatarsophalangeal_capsule") {
            setPath(d, s.mtpCenters[2] + glm::vec3(0.0f, 0.0f, -0.003f * b),
                    s.mtpCenters[2] + glm::vec3(sx * 0.006f * b, 0.0f, 0.0f),
                    {s.mtpCenters[2] + glm::vec3(sx * 0.004f * b, 0.0f, 0.004f * b)});
            d.width = 0.0120f; d.thickness = 0.0014f; d.geometryKind = "capsule";
        } else if (baseId == "interphalangeal_capsule") {
            setPath(d, s.pipCenters[2] + glm::vec3(0.0f, 0.0f, -0.002f * b),
                    s.pipCenters[2] + glm::vec3(sx * 0.004f * b, 0.0f, 0.0f),
                    {s.pipCenters[2] + glm::vec3(0.0f, 0.0f, 0.003f * b)});
            d.width = 0.0080f; d.thickness = 0.0012f; d.geometryKind = "capsule";
        } else if (baseId == "ankle_capsule") {
            setPath(d, s.medialMalleolus + glm::vec3(0.0f, -0.004f * b, 0.0f),
                    s.lateralMalleolus + glm::vec3(0.0f, -0.004f * b, 0.0f),
                    {s.talocruralCenter + glm::vec3(0.0f, 0.0f, 0.016f * b),
                     s.talocruralCenter + glm::vec3(0.0f, 0.0f, -0.016f * b)});
            d.width = 0.0260f; d.thickness = 0.0020f; d.geometryKind = "capsule";
        } else if (baseId == "plantar_aponeurosis") {
            setPath(d, s.plantarAponeurosisOrigin, s.plantarAponeurosisInsertion,
                    {glm::mix(s.plantarAponeurosisOrigin, s.plantarAponeurosisInsertion, 0.35f) +
                     glm::vec3(0.0f, -0.005f * b, 0.0f),
                     glm::mix(s.plantarAponeurosisOrigin, s.plantarAponeurosisInsertion, 0.72f) +
                     glm::vec3(0.0f, -0.002f * b, 0.0f)});
            d.width = 0.0340f; d.thickness = 0.0016f; d.geometryKind = "aponeurosis";
        } else if (baseId == "superficial_fascia_thigh") {
            setPath(d, s.hipJoint + glm::vec3(sx * 0.020f * b, -0.030f * b, 0.0f),
                    s.kneeCenter + glm::vec3(sx * 0.022f * b, 0.030f * b, 0.0f),
                    {glm::mix(s.hipJoint, s.kneeCenter, 0.5f) + glm::vec3(sx * 0.028f * b, 0.0f, 0.006f * b)});
            d.width = 0.0500f; d.thickness = 0.0014f; d.geometryKind = "sheet";
        } else if (baseId == "fascia_lata") {
            setPath(d, s.tensorFasciaeLataeOrigin, s.tensorFasciaeLataeInsertion,
                    {glm::mix(s.hipJoint, s.kneeCenter, 0.35f) + glm::vec3(sx * 0.030f * b, 0.0f, 0.0f),
                     glm::mix(s.hipJoint, s.kneeCenter, 0.72f) + glm::vec3(sx * 0.026f * b, 0.0f, 0.004f * b)});
            d.width = 0.0300f; d.thickness = 0.0018f; d.geometryKind = "sheet";
        } else if (baseId == "lateral_thigh_septum") {
            setPath(d, s.greaterTrochanter, s.lateralEpicondyle,
                    {glm::mix(s.greaterTrochanter, s.lateralEpicondyle, 0.5f) + glm::vec3(sx * 0.010f * b, 0.0f, 0.0f)});
            d.width = 0.0160f; d.thickness = 0.0016f; d.geometryKind = "septum";
        } else if (baseId == "gluteal_aponeurosis") {
            setPath(d, s.gluteusMaximusOrigin, s.gluteusMaximusInsertion,
                    {glm::mix(s.gluteusMaximusOrigin, s.gluteusMaximusInsertion, 0.5f) +
                     glm::vec3(0.0f, 0.0f, -0.006f * b)});
            d.width = 0.0400f; d.thickness = 0.0016f; d.geometryKind = "aponeurosis";
        } else if (baseId == "tendon_sheath_achilles") {
            setPath(d, glm::mix(s.soleusOrigin, s.soleusInsertion, 0.55f) + glm::vec3(0.0f, 0.0f, -0.010f * b),
                    s.calcanealTuberosity + glm::vec3(0.0f, 0.006f * b, -0.004f * b),
                    {s.calcanealTuberosity + glm::vec3(0.0f, 0.020f * b, -0.014f * b)});
            d.width = 0.0160f; d.thickness = 0.0040f; d.geometryKind = "sheath";
        } else if (baseId == "superior_extensor_retinaculum_leg") {
            setPath(d, s.tibialShaft[4] + glm::vec3(0.0f, 0.0f, 0.010f * b),
                    s.fibularShaft[4] + glm::vec3(0.0f, 0.0f, 0.010f * b),
                    {s.distalTibiofibularSyndesmosis + glm::vec3(0.0f, 0.0f, 0.014f * b)});
            d.width = 0.0180f; d.thickness = 0.0020f; d.geometryKind = "retinaculum";
        } else if (baseId == "inferior_extensor_retinaculum_leg") {
            setPath(d, s.medialMalleolus + glm::vec3(0.0f, 0.0f, 0.012f * b),
                    s.calcanealCuboidFacet + glm::vec3(0.0f, 0.0f, 0.012f * b),
                    {s.dorsalFootCenter + glm::vec3(0.0f, 0.006f * b, 0.0f)});
            d.width = 0.0180f; d.thickness = 0.0020f; d.geometryKind = "retinaculum";
        } else if (baseId == "flexor_retinaculum_leg") {
            setPath(d, s.medialMalleolus + glm::vec3(0.0f, -0.014f * b, -0.006f * b),
                    s.calcanealTuberosityMedial + glm::vec3(0.0f, 0.004f * b, 0.004f * b),
                    {s.sustentaculumTali + glm::vec3(0.0f, -0.004f * b, 0.0f)});
            d.width = 0.0180f; d.thickness = 0.0020f; d.geometryKind = "retinaculum";
        } else if (baseId == "fibular_retinaculum") {
            setPath(d, s.lateralMalleolusTip,
                    s.calcanealTuberosityLateral + glm::vec3(0.0f, 0.006f * b, 0.004f * b),
                    {glm::mix(s.lateralMalleolusTip, s.calcanealTuberosityLateral, 0.5f) +
                     glm::vec3(sx * 0.002f * b, 0.0f, 0.0f)});
            d.width = 0.0140f; d.thickness = 0.0018f; d.geometryKind = "retinaculum";
        }
    }
}


}  // namespace

std::vector<FasciaDefinition> FasciaCatalogue::createDefaultHuman() {
    CharacterSkeleton skeleton;
    const auto restWorld = skeleton.restWorld();
    const auto shoulderLayout =
        CharacterShoulderGirdleLandmarks::build(
            skeleton, CharacterAnatomyProfile::defaultHuman());
    std::vector<FasciaDefinition> out;
    out.reserve(64);
    // Task 05 vertebral-column ligament guidance: all spinal ligaments are
    // authored against the actual calibrated rest column (neutral positions
    // converted back to the legacy design-space input convention expected by
    // addStructure*Explicit). This keeps principal ligaments attached to the
    // reconstructed vertebral bodies, arches, transverse/spinous processes and
    // sacrum instead of floating generic paths.
    const float invCalib = 1.0f / CharacterSkeleton::statureScale();
    const auto design = [&](const glm::vec3& neutral) {
        return neutral * invCalib;
    };
    const std::array<CharacterBoneId, 24> spBones = {
        CharacterBoneId::Cervical1, CharacterBoneId::Cervical2,
        CharacterBoneId::Cervical3, CharacterBoneId::Cervical4,
        CharacterBoneId::Cervical5, CharacterBoneId::Cervical6,
        CharacterBoneId::Cervical7, CharacterBoneId::Thoracic1,
        CharacterBoneId::Thoracic2, CharacterBoneId::Thoracic3,
        CharacterBoneId::Thoracic4, CharacterBoneId::Thoracic5,
        CharacterBoneId::Thoracic6, CharacterBoneId::Thoracic7,
        CharacterBoneId::Thoracic8, CharacterBoneId::Thoracic9,
        CharacterBoneId::Thoracic10, CharacterBoneId::Thoracic11,
        CharacterBoneId::Thoracic12, CharacterBoneId::Lumbar1,
        CharacterBoneId::Lumbar2, CharacterBoneId::Lumbar3,
        CharacterBoneId::Lumbar4, CharacterBoneId::Lumbar5};
    std::array<glm::vec3, 24> spC{}, spX{}, spY{}, spZ{};
    for (size_t i = 0; i < spBones.size(); ++i)
        spC[i] = glm::vec3(restWorld[static_cast<size_t>(spBones[i])][3]);
    for (size_t i = 0; i < spBones.size(); ++i) {
        glm::vec3 up = i == 0 ? spC[0] - spC[1]
                     : (i == 23 ? spC[22] - spC[23]
                                : spC[i - 1] - spC[i + 1]);
        up = glm::normalize(up);
        glm::vec3 ant(0.0f, 0.0f, 1.0f);
        ant -= up * glm::dot(ant, up);
        if (glm::length(ant) < 1.0e-4f) ant = glm::vec3(1.0f, 0.0f, 0.0f);
        ant = glm::normalize(ant);
        spY[i] = up;
        spZ[i] = ant;
        spX[i] = glm::normalize(glm::cross(up, ant));
    }
    const std::array<float, 23> spDepth = {
        0.014f, 0.014f, 0.015f, 0.015f, 0.016f, 0.017f,
        0.018f, 0.019f, 0.020f, 0.021f, 0.022f, 0.023f,
        0.024f, 0.025f, 0.026f, 0.027f, 0.028f, 0.029f,
        0.030f, 0.031f, 0.032f, 0.034f, 0.036f};
    const std::array<float, 23> spHeight = {
        0.0155f, 0.0160f, 0.0165f, 0.0165f, 0.0165f, 0.0160f,
        0.0210f, 0.0215f, 0.0220f, 0.0220f, 0.0225f, 0.0225f,
        0.0230f, 0.0230f, 0.0235f, 0.0235f, 0.0240f, 0.0240f,
        0.0215f, 0.0220f, 0.0225f, 0.0225f, 0.0230f};
    const auto spPoint = [&](size_t i, float lx, float ly, float lz) {
        return spC[i] + spX[i] * lx + spY[i] * ly + spZ[i] * lz;
    };
    const auto spDepthAt = [&](size_t i) {
        return i == 0 ? 0.016f : spDepth[i - 1];
    };
    const auto spCanalR = [&](size_t i) {
        if (i <= 6) return 0.0060f;
        if (i <= 18) return 0.0050f;
        return 0.0068f;
    };
    const auto spCanalZ = [&](size_t i) {
        return -(0.5f * spDepthAt(i) + spCanalR(i) + 0.0012f);
    };
    const auto spSpinLen = [&](size_t i) {
        if (i == 0) return 0.0f;
        if (i <= 6) {
            const int li = static_cast<int>(i) - 1;
            return i == 6 ? 0.029f : 0.017f + 0.001f * static_cast<float>(li);
        }
        if (i <= 18) {
            const int li = static_cast<int>(i) - 7;
            float len = 0.024f + 0.008f * std::sin(
                glm::pi<float>() * (static_cast<float>(li) + 0.5f) / 12.0f);
            if (i == 7) len = 0.027f;
            if (i == 18) len *= 0.86f;
            return len;
        }
        const float li = static_cast<float>(i - 19);
        return i == 19 ? 0.025f : (0.021f + 0.003f * li / 4.0f);
    };
    const auto spSpinTip = [&](size_t i) {
        const int li = i <= 6 ? static_cast<int>(i) - 1
                    : (i <= 18 ? static_cast<int>(i) - 7
                               : static_cast<int>(i) - 19);
        float drop = i <= 6
            ? (-0.004f + 0.0005f * static_cast<float>(li))
            : (i <= 18
                   ? (-0.004f - 0.016f * std::sin(
                          glm::pi<float>() * (static_cast<float>(li) + 0.6f) / 12.5f))
                   : (-0.0030f - 0.0010f * static_cast<float>(li)));
        if (i == 6) drop = -0.010f;
        if (i == 7) drop = -0.005f;
        if (i == 18 || i == 19) drop *= 0.55f;
        return spPoint(i, 0.0f, drop,
                       spCanalZ(i) - 2.0f * spCanalR(i) -
                           1.30f * (i <= 6 ? 0.0029f
                                    : (i <= 18 ? 0.0032f : 0.0048f)) -
                           spSpinLen(i));
    };
    const glm::vec3 spSacrumTop = spC[23] - spY[23] *
        (0.5f * spHeight[22] + 0.0090f);
    const float spSacrumTilt = glm::radians(36.0f);
    const glm::vec3 spSacrumApex = spSacrumTop +
        glm::vec3(0.0f, -0.108f * std::cos(spSacrumTilt),
                  -0.108f * std::sin(spSacrumTilt));
    const glm::vec3 spSacrumAxis = glm::normalize(spSacrumTop - spSacrumApex);
    const auto spSacrumPoint = [&](float t, float lx, float lz) {
        const glm::vec3 base = glm::mix(spSacrumTop, spSacrumApex, t);
        const glm::vec3 ant = glm::normalize(
            glm::vec3(0, 0, 1) - spSacrumAxis * spSacrumAxis.z);
        return base + glm::cross(spSacrumAxis, ant) * lx + ant * lz;
    };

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
    addBilateral(out, "bicipital_aponeurosis", "Bicipital Aponeurosis",
                 AnatomicalLayer::FasciaDeep, CharacterRegion::LeftForearm,
                 restWorld, CharacterBoneId::LeftHumerus,
                 {0.214f, 1.205f, 0.026f}, CharacterBoneId::LeftUlna,
                 {0.184f, 1.12f, 0.034f}, {0.010f, 0.0f, 0.028f},
                 0.0013f, 0.028f, 1.15f, false);
    addBilateral(out, "gluteal_aponeurosis", "Gluteal Aponeurosis",
                 AnatomicalLayer::FasciaDeep, CharacterRegion::Pelvis,
                 restWorld, CharacterBoneId::Pelvis,
                 {0.105f, 0.955f, -0.045f}, CharacterBoneId::LeftFemur,
                 {0.138f, 0.86f, -0.012f}, {0.030f, 0.0f, -0.025f},
                 0.0018f, 0.042f, 1.10f, false);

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


    // ── Task 12 comprehensive fascia / aponeurosis / ligament additions ──
    addStructureBilateralExplicit(out, "superficial_fascia_neck", "Superficial Fascia Neck",
        AnatomicalLayer::FasciaSuperficial, CharacterRegion::Neck, restWorld,
        CharacterBoneId::Skull, {0.0450f, 1.6600f, 0.0050f}, CharacterBoneId::LeftClavicle, {0.0550f, 1.5100f, 0.0350f},
        {{0.0500f, 1.5800f, 0.0200f}}, 0.0015f, 0.0550f, 0.30f,
        false, "SuperficialFascia", "sheet", "carotid triangle",
        "platysma;sternocleidomastoid", 0.12f);
    addStructureBilateralExplicit(out, "superficial_fascia_thorax", "Superficial Fascia Thorax",
        AnatomicalLayer::FasciaSuperficial, CharacterRegion::Thorax, restWorld,
        CharacterBoneId::LeftClavicle, {0.0700f, 1.5000f, 0.0600f}, CharacterBoneId::Sternum, {0.0200f, 1.3000f, 0.1000f},
        {{0.0450f, 1.4000f, 0.0950f}}, 0.0016f, 0.0750f, 0.32f,
        false, "SuperficialFascia", "sheet", "pectoral region",
        "pectoralis_major", 0.12f);
    addStructureBilateralExplicit(out, "superficial_fascia_back", "Superficial Fascia Back",
        AnatomicalLayer::FasciaSuperficial, CharacterRegion::Thorax, restWorld,
        CharacterBoneId::Thoracic3, {0.0350f, 1.4000f, -0.0850f}, CharacterBoneId::Lumbar3, {0.0400f, 1.1600f, -0.0800f},
        {{0.0380f, 1.2800f, -0.0850f}}, 0.0016f, 0.0850f, 0.32f,
        false, "SuperficialFascia", "sheet", "posterior thorax",
        "latissimus_dorsi;trapezius", 0.12f);
    addStructureBilateralExplicit(out, "superficial_fascia_forearm", "Superficial Fascia Forearm",
        AnatomicalLayer::FasciaSuperficial, CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftElbow, {0.2050f, 1.2000f, 0.0000f}, CharacterBoneId::LeftWrist, {0.2050f, 0.9500f, 0.0000f},
        {{0.2150f, 1.0800f, 0.0080f}}, 0.0014f, 0.0500f, 0.30f,
        false, "SuperficialFascia", "sheet", "forearm compartment",
        "forearm_flexor_digitorum_superficialis", 0.12f);
    addStructureBilateralExplicit(out, "superficial_fascia_hand", "Superficial Fascia Hand",
        AnatomicalLayer::FasciaSuperficial, CharacterRegion::LeftHand, restWorld,
        CharacterBoneId::LeftCarpals, {0.2050f, 0.9450f, 0.0000f}, CharacterBoneId::LeftMetacarpal3, {0.2120f, 0.8950f, 0.0000f},
        {{0.2090f, 0.9200f, 0.0040f}}, 0.0012f, 0.0400f, 0.28f,
        false, "SuperficialFascia", "sheet", "dorsal hand",
        "forearm_extensor_digitorum", 0.12f);
    addStructureBilateralExplicit(out, "superficial_fascia_gluteal", "Superficial Fascia Gluteal",
        AnatomicalLayer::FasciaSuperficial, CharacterRegion::Pelvis, restWorld,
        CharacterBoneId::Sacrum, {0.0700f, 0.9600f, -0.0750f}, CharacterBoneId::LeftFemur, {0.1100f, 0.8700f, -0.0350f},
        {{0.0950f, 0.9200f, -0.0600f}}, 0.0018f, 0.0750f, 0.34f,
        false, "SuperficialFascia", "sheet", "gluteal region",
        "gluteus_maximus", 0.12f);
    addStructureBilateralExplicit(out, "superficial_fascia_lower_leg", "Superficial Fascia Lower Leg",
        AnatomicalLayer::FasciaSuperficial, CharacterRegion::LeftLowerLeg, restWorld,
        CharacterBoneId::LeftKnee, {0.0950f, 0.4900f, 0.0000f}, CharacterBoneId::LeftAnkle, {0.0950f, 0.1000f, -0.0100f},
        {{0.1000f, 0.3000f, -0.0200f}}, 0.0015f, 0.0520f, 0.30f,
        false, "SuperficialFascia", "sheet", "crural region",
        "soleus", 0.12f);
    addStructureBilateralExplicit(out, "superficial_fascia_foot", "Superficial Fascia Foot",
        AnatomicalLayer::FasciaSuperficial, CharacterRegion::LeftFoot, restWorld,
        CharacterBoneId::LeftTarsals, {0.0900f, 0.0550f, 0.0000f}, CharacterBoneId::LeftMetatarsal3, {0.0960f, 0.0300f, 0.0450f},
        {{0.0940f, 0.0450f, 0.0250f}}, 0.0012f, 0.0450f, 0.28f,
        false, "SuperficialFascia", "sheet", "dorsal foot",
        "extensor_digitorum_brevis", 0.12f);
    addStructureBilateralExplicit(out, "temporal_fascia", "Temporal Fascia",
        AnatomicalLayer::FasciaDeep, CharacterRegion::Face, restWorld,
        CharacterBoneId::Skull, {0.0600f, 1.7800f, 0.0200f}, CharacterBoneId::Mandible, {0.0500f, 1.7000f, 0.0200f},
        {{0.0580f, 1.7400f, 0.0200f}}, 0.0015f, 0.0500f, 1.05f,
        true, "DeepFascia", "sheet", "temporal fossa",
        "temporalis", 0.12f);
    addStructureBilateralExplicit(out, "deep_cervical_fascia_investing", "Deep Cervical Fascia Investing",
        AnatomicalLayer::FasciaDeep, CharacterRegion::Neck, restWorld,
        CharacterBoneId::Skull, {0.0400f, 1.6800f, 0.0000f}, CharacterBoneId::LeftClavicle, {0.0600f, 1.5000f, 0.0300f},
        {{0.0520f, 1.5800f, 0.0180f}}, 0.0018f, 0.0600f, 1.20f,
        true, "DeepFascia", "sheet", "carotid triangle",
        "sternocleidomastoid;trapezius", 0.12f);
    addStructureBilateralExplicit(out, "axillary_fascia", "Axillary Fascia",
        AnatomicalLayer::FasciaDeep, CharacterRegion::LeftUpperArm, restWorld,
        CharacterBoneId::LeftScapula, {0.1400f, 1.4300f, -0.0200f}, CharacterBoneId::LeftHumerus, {0.2000f, 1.3800f, 0.0200f},
        {{0.1700f, 1.4050f, 0.0020f}}, 0.0018f, 0.0600f, 1.10f,
        true, "DeepFascia", "sheet", "axillary passage",
        "pectoralis_minor;latissimus_dorsi", 0.12f);
    addStructureBilateralExplicit(out, "pectoral_fascia", "Pectoral Fascia",
        AnatomicalLayer::FasciaDeep, CharacterRegion::Thorax, restWorld,
        CharacterBoneId::LeftClavicle, {0.0750f, 1.5000f, 0.0600f}, CharacterBoneId::Sternum, {0.0200f, 1.3600f, 0.1000f},
        {{0.0480f, 1.4300f, 0.0900f}}, 0.0018f, 0.0850f, 1.15f,
        true, "DeepFascia", "sheet", "pectoral region",
        "pectoralis_major", 0.12f);
    addStructureBilateralExplicit(out, "clavipectoral_fascia", "Clavipectoral Fascia",
        AnatomicalLayer::FasciaDeep, CharacterRegion::Thorax, restWorld,
        CharacterBoneId::LeftClavicle, {0.0900f, 1.4900f, 0.0400f}, CharacterBoneId::LeftRibsUpper, {0.0800f, 1.3800f, 0.0700f},
        {{0.0860f, 1.4300f, 0.0600f}}, 0.0016f, 0.0550f, 1.10f,
        true, "DeepFascia", "sheet", "axillary passage",
        "pectoralis_minor;subclavius", 0.12f);
    addStructureBilateralExplicit(out, "endothoracic_fascia", "Endothoracic Fascia",
        AnatomicalLayer::FasciaDeep, CharacterRegion::Thorax, restWorld,
        CharacterBoneId::LeftRibsUpper, {0.1200f, 1.3800f, 0.0100f}, CharacterBoneId::Sternum, {0.0250f, 1.3000f, 0.0900f},
        {{0.0750f, 1.3400f, 0.0500f}}, 0.0014f, 0.1000f, 1.05f,
        true, "DeepFascia", "sheet", "pleural space",
        "intercostales_interni", 0.12f);
    addStructureBilateralExplicit(out, "external_oblique_aponeurosis", "External Oblique Aponeurosis",
        AnatomicalLayer::FasciaDeep, CharacterRegion::Abdomen, restWorld,
        CharacterBoneId::LeftRibsLower, {0.1000f, 1.3000f, 0.0400f}, CharacterBoneId::Pelvis, {0.0800f, 0.9800f, 0.0700f},
        {{0.0920f, 1.1400f, 0.0700f}}, 0.0016f, 0.0700f, 1.10f,
        false, "Aponeurosis", "aponeurosis", "lateral abdominal wall",
        "obliques_external", 0.12f);
    addStructureBilateralExplicit(out, "internal_oblique_aponeurosis", "Internal Oblique Aponeurosis",
        AnatomicalLayer::FasciaDeep, CharacterRegion::Abdomen, restWorld,
        CharacterBoneId::LeftIlium, {0.0700f, 1.0000f, 0.0400f}, CharacterBoneId::LeftRibsLower, {0.0800f, 1.2800f, 0.0600f},
        {{0.0760f, 1.1400f, 0.0620f}}, 0.0016f, 0.0680f, 1.12f,
        false, "Aponeurosis", "aponeurosis", "lateral abdominal wall",
        "obliques_internal", 0.12f);
    addStructureBilateralExplicit(out, "transversus_abdominis_aponeurosis", "Transversus Abdominis Aponeurosis",
        AnatomicalLayer::FasciaDeep, CharacterRegion::Abdomen, restWorld,
        CharacterBoneId::Pelvis, {0.0600f, 1.0000f, 0.0500f}, CharacterBoneId::Sternum, {0.0200f, 1.3000f, 0.0850f},
        {{0.0450f, 1.1500f, 0.0780f}}, 0.0016f, 0.0820f, 1.15f,
        false, "Aponeurosis", "aponeurosis", "rectus sheath",
        "transversus_abdominis", 0.12f);
    addStructureBilateralExplicit(out, "transversalis_fascia", "Transversalis Fascia",
        AnatomicalLayer::FasciaDeep, CharacterRegion::Abdomen, restWorld,
        CharacterBoneId::Pelvis, {0.0800f, 0.9800f, 0.0200f}, CharacterBoneId::LeftRibsLower, {0.0900f, 1.3200f, 0.0400f},
        {{0.0860f, 1.1500f, 0.0360f}}, 0.0015f, 0.0800f, 1.08f,
        false, "DeepFascia", "sheet", "preperitoneal space",
        "transversus_abdominis", 0.12f);
    addStructureBilateralExplicit(out, "iliac_fascia", "Iliac Fascia",
        AnatomicalLayer::FasciaDeep, CharacterRegion::LeftThigh, restWorld,
        CharacterBoneId::Pelvis, {0.0600f, 0.9700f, 0.0200f}, CharacterBoneId::LeftFemur, {0.0900f, 0.9000f, 0.0200f},
        {{0.0740f, 0.9350f, 0.0240f}}, 0.0016f, 0.0600f, 1.05f,
        false, "DeepFascia", "sheet", "femoral triangle",
        "iliopsoas", 0.12f);
    addStructureBilateralExplicit(out, "pelvic_fascia", "Pelvic Fascia",
        AnatomicalLayer::FasciaDeep, CharacterRegion::Pelvis, restWorld,
        CharacterBoneId::Sacrum, {0.0250f, 0.9500f, -0.0500f}, CharacterBoneId::LeftPubis, {0.0450f, 0.9000f, 0.0200f},
        {{0.0400f, 0.9250f, -0.0100f}}, 0.0016f, 0.0700f, 1.10f,
        false, "DeepFascia", "sheet", "pelvic cavity",
        "obturator_internus;piriformis", 0.12f);
    addStructureBilateralExplicit(out, "gluteal_fascia", "Gluteal Fascia",
        AnatomicalLayer::FasciaDeep, CharacterRegion::Pelvis, restWorld,
        CharacterBoneId::Sacrum, {0.0600f, 0.9600f, -0.0700f}, CharacterBoneId::LeftFemur, {0.1100f, 0.8700f, -0.0400f},
        {{0.0880f, 0.9150f, -0.0600f}}, 0.0018f, 0.0800f, 1.20f,
        true, "DeepFascia", "sheet", "gluteal region",
        "gluteus_maximus;gluteus_medius", 0.12f);
    addStructureBilateralExplicit(out, "iliotibial_tract", "Iliotibial Tract",
        AnatomicalLayer::FasciaDeep, CharacterRegion::LeftThigh, restWorld,
        CharacterBoneId::LeftIlium, {0.1200f, 0.9900f, 0.0200f}, CharacterBoneId::LeftTibia, {0.1080f, 0.5200f, 0.0100f},
        {{0.1320f, 0.8000f, 0.0300f}, {0.1200f, 0.6400f, 0.0200f}}, 0.0020f, 0.0380f, 1.35f,
        true, "Aponeurosis", "aponeurosis", "lateral thigh",
        "tensor_fasciae_latae;gluteus_maximus", 0.12f);
    addStructureBilateralExplicit(out, "crural_fascia", "Crural Fascia",
        AnatomicalLayer::FasciaDeep, CharacterRegion::LeftLowerLeg, restWorld,
        CharacterBoneId::LeftKnee, {0.1000f, 0.5000f, 0.0200f}, CharacterBoneId::LeftAnkle, {0.0900f, 0.1000f, -0.0100f},
        {{0.1020f, 0.3000f, 0.0060f}}, 0.0017f, 0.0620f, 1.20f,
        true, "DeepFascia", "sheet", "crural compartment",
        "tibialis_anterior;gastrocnemius_medialis", 0.12f);
    addStructureBilateralExplicit(out, "medial_arm_septum", "Medial Intermuscular Septum Arm",
        AnatomicalLayer::FasciaDeep, CharacterRegion::LeftUpperArm, restWorld,
        CharacterBoneId::LeftHumerus, {0.1850f, 1.4400f, 0.0000f}, CharacterBoneId::LeftHumerus, {0.1900f, 1.2200f, 0.0000f},
        {{0.1860f, 1.3300f, 0.0000f}}, 0.0015f, 0.0280f, 1.10f,
        false, "IntermuscularSeptum", "septum", "flexor compartment",
        "biceps_brachii;triceps_medial_head", 0.12f);
    addStructureBilateralExplicit(out, "posterior_arm_septum", "Posterior Intermuscular Septum Arm",
        AnatomicalLayer::FasciaDeep, CharacterRegion::LeftUpperArm, restWorld,
        CharacterBoneId::LeftHumerus, {0.2150f, 1.4400f, -0.0200f}, CharacterBoneId::LeftHumerus, {0.2150f, 1.2200f, -0.0200f},
        {{0.2150f, 1.3300f, -0.0200f}}, 0.0015f, 0.0260f, 1.10f,
        false, "IntermuscularSeptum", "septum", "extensor compartment",
        "triceps_lateral_head", 0.12f);
    addStructureBilateralExplicit(out, "medial_thigh_septum", "Medial Intermuscular Septum Thigh",
        AnatomicalLayer::FasciaDeep, CharacterRegion::LeftThigh, restWorld,
        CharacterBoneId::LeftFemur, {0.0600f, 0.9000f, 0.0000f}, CharacterBoneId::LeftFemur, {0.0700f, 0.5600f, 0.0000f},
        {{0.0650f, 0.7300f, 0.0000f}}, 0.0017f, 0.0320f, 1.18f,
        false, "IntermuscularSeptum", "septum", "adductor compartment",
        "vastus_medialis;adductor_magnus", 0.12f);
    addStructureBilateralExplicit(out, "posterior_thigh_septum", "Posterior Intermuscular Septum Thigh",
        AnatomicalLayer::FasciaDeep, CharacterRegion::LeftThigh, restWorld,
        CharacterBoneId::LeftFemur, {0.0800f, 0.9000f, -0.0300f}, CharacterBoneId::LeftFemur, {0.0850f, 0.5600f, -0.0300f},
        {{0.0820f, 0.7300f, -0.0300f}}, 0.0017f, 0.0320f, 1.20f,
        false, "IntermuscularSeptum", "septum", "posterior thigh",
        "biceps_femoris_long_head;semitendinosus", 0.12f);
    addStructureBilateralExplicit(out, "transverse_intermuscular_septum", "Transverse Intermuscular Septum Thigh",
        AnatomicalLayer::FasciaDeep, CharacterRegion::LeftThigh, restWorld,
        CharacterBoneId::LeftFemur, {0.0900f, 0.8200f, -0.0400f}, CharacterBoneId::LeftFemur, {0.1000f, 0.6000f, -0.0400f},
        {{0.0950f, 0.7100f, -0.0400f}}, 0.0015f, 0.0280f, 1.10f,
        false, "IntermuscularSeptum", "septum", "posterior thigh",
        "vastus_intermedius;biceps_femoris_short_head", 0.12f);
    addStructureBilateralExplicit(out, "anterior_leg_septum", "Anterior Intermuscular Septum Leg",
        AnatomicalLayer::FasciaDeep, CharacterRegion::LeftLowerLeg, restWorld,
        CharacterBoneId::LeftTibia, {0.1050f, 0.4600f, 0.0100f}, CharacterBoneId::LeftTibia, {0.0950f, 0.1200f, 0.0000f},
        {{0.1000f, 0.2900f, 0.0060f}}, 0.0015f, 0.0260f, 1.15f,
        false, "IntermuscularSeptum", "septum", "anterior leg",
        "tibialis_anterior;extensor_digitorum_longus", 0.12f);
    addStructureBilateralExplicit(out, "posterior_leg_septum", "Posterior Intermuscular Septum Leg",
        AnatomicalLayer::FasciaDeep, CharacterRegion::LeftLowerLeg, restWorld,
        CharacterBoneId::LeftTibia, {0.0980f, 0.4500f, -0.0200f}, CharacterBoneId::LeftTibia, {0.0900f, 0.1000f, -0.0150f},
        {{0.0940f, 0.2800f, -0.0180f}}, 0.0015f, 0.0260f, 1.15f,
        false, "IntermuscularSeptum", "septum", "deep posterior leg",
        "soleus;tibialis_posterior", 0.12f);
    addStructureBilateralExplicit(out, "antebrachial_fascia", "Antebrachial Fascia",
        AnatomicalLayer::FasciaDeep, CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftHumerus, {0.2050f, 1.2000f, 0.0000f}, CharacterBoneId::LeftCarpals, {0.2050f, 0.9500f, 0.0000f},
        {{0.2150f, 1.0800f, 0.0060f}}, 0.0015f, 0.0520f, 1.15f,
        true, "DeepFascia", "sheet", "forearm compartments",
        "forearm_flexor_digitorum_superficialis", 0.12f);
    addStructureBilateralExplicit(out, "dorsal_hand_fascia", "Dorsal Hand Fascia",
        AnatomicalLayer::FasciaDeep, CharacterRegion::LeftHand, restWorld,
        CharacterBoneId::LeftCarpals, {0.2050f, 0.9450f, -0.0100f}, CharacterBoneId::LeftMetacarpal3, {0.2120f, 0.9000f, -0.0100f},
        {{0.2090f, 0.9220f, -0.0100f}}, 0.0012f, 0.0420f, 1.00f,
        false, "DeepFascia", "sheet", "dorsal hand",
        "forearm_extensor_digitorum", 0.12f);
    addStructureBilateralExplicit(out, "dorsal_foot_fascia", "Dorsal Foot Fascia",
        AnatomicalLayer::FasciaDeep, CharacterRegion::LeftFoot, restWorld,
        CharacterBoneId::LeftTarsals, {0.0900f, 0.0550f, -0.0050f}, CharacterBoneId::LeftMetatarsal3, {0.0960f, 0.0300f, 0.0450f},
        {{0.0940f, 0.0420f, 0.0200f}}, 0.0012f, 0.0460f, 1.00f,
        false, "DeepFascia", "sheet", "dorsal foot",
        "extensor_digitorum_brevis", 0.12f);
    addStructureBilateralExplicit(out, "plantar_fascia_deep", "Deep Plantar Fascia",
        AnatomicalLayer::FasciaDeep, CharacterRegion::LeftFoot, restWorld,
        CharacterBoneId::LeftCalcaneus, {0.0950f, 0.0320f, -0.0300f}, CharacterBoneId::LeftMetatarsal3, {0.0960f, 0.0260f, 0.0520f},
        {{0.0950f, 0.0280f, 0.0100f}}, 0.0015f, 0.0550f, 1.25f,
        true, "DeepFascia", "sheet", "plantar foot",
        "flexor_digitorum_brevis", 0.12f);
    addStructureBilateralExplicit(out, "alar_ligament", "Alar Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::Neck, restWorld,
        CharacterBoneId::Skull, design({0.0160f, 1.5980f, 0.0040f}),
        CharacterBoneId::Cervical2, design({0.0040f, 1.5380f, 0.0090f}),
        {design({0.0080f, 1.5700f, 0.0070f})}, 0.0014f, 0.0080f, 1.55f,
        true, "Ligament", "ligament", "craniovertebral junction",
        "longus_capitis", 0.12f);
    addStructureBilateralExplicit(out, "atlanto_occipital_ligament", "Atlanto-Occipital Membrane",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::Neck, restWorld,
        CharacterBoneId::Skull, design({0.0200f, 1.5920f, -0.0060f}),
        CharacterBoneId::Cervical1, design({0.0220f, 1.5480f, -0.0040f}),
        {design({0.0210f, 1.5700f, -0.0050f})}, 0.0014f, 0.0220f, 1.40f,
        true, "Ligament", "ligament", "foramen magnum",
        "longus_capitis", 0.12f);
    addStructureBilateralExplicit(out, "atlantoaxial_ligament", "Atlanto-Axial Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::Neck, restWorld,
        CharacterBoneId::Cervical1, design({0.0200f, 1.5440f, -0.0060f}),
        CharacterBoneId::Cervical2, design({0.0200f, 1.5220f, -0.0080f}),
        {design({0.0200f, 1.5330f, -0.0070f})}, 0.0014f, 0.0200f, 1.45f,
        true, "Ligament", "ligament", "atlantoaxial joint",
        "longus_colli", 0.12f);
    {
        std::vector<glm::vec3> cervPath;
        for (size_t i = 1; i <= 6; ++i)
            cervPath.push_back(design(spPoint(i, 0.0245f, 0.0f,
                spCanalZ(i) + 0.42f * spDepthAt(i))));
        addStructureBilateralExplicit(out, "intertransverse_cervical", "Intertransverse Ligament Cervical",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::Neck, restWorld,
            CharacterBoneId::Cervical2, cervPath.front(),
            CharacterBoneId::Cervical7, cervPath.back(),
            std::vector<glm::vec3>(cervPath.begin() + 1, cervPath.end() - 1),
            0.0012f, 0.0080f, 1.30f,
            true, "Ligament", "ligament", "cervical spine",
            "longus_colli;scalenus_medius", 0.12f);
        std::vector<glm::vec3> thorPath;
        for (size_t i = 7; i <= 18; ++i)
            thorPath.push_back(design(spPoint(i, 0.0320f, 0.0f,
                spCanalZ(i) - 0.0020f)));
        addStructureBilateralExplicit(out, "intertransverse_thoracic", "Intertransverse Ligament Thoracic",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::Thorax, restWorld,
            CharacterBoneId::Thoracic1, thorPath.front(),
            CharacterBoneId::Thoracic12, thorPath.back(),
            std::vector<glm::vec3>(thorPath.begin() + 1, thorPath.end() - 1),
            0.0012f, 0.0080f, 1.30f,
            true, "Ligament", "ligament", "thoracic spine",
            "rotatores;multifidus", 0.12f);
        std::vector<glm::vec3> lumbPath;
        for (size_t i = 19; i <= 23; ++i)
            lumbPath.push_back(design(spPoint(i, 0.0430f, 0.0f,
                spCanalZ(i) - 0.0040f)));
        addStructureBilateralExplicit(out, "intertransverse_lumbar", "Intertransverse Ligament Lumbar",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::Abdomen, restWorld,
            CharacterBoneId::Lumbar1, lumbPath.front(),
            CharacterBoneId::Lumbar5, lumbPath.back(),
            std::vector<glm::vec3>(lumbPath.begin() + 1, lumbPath.end() - 1),
            0.0013f, 0.0100f, 1.35f,
            true, "Ligament", "ligament", "lumbar spine",
            "quadratus_lumborum;multifidus", 0.12f);
        // Regional facet joint capsules follow the articular pillar line.
        const auto facetPath = [&](size_t first, size_t last) {
            std::vector<glm::vec3> path;
            for (size_t i = first; i <= last; ++i) {
                const float pedR = i <= 6 ? 0.0031f
                                 : (i <= 18 ? 0.0030f : 0.0045f);
                const float px = spCanalR(i) + pedR * 0.85f + 0.0008f;
                path.push_back(design(spPoint(i, px, 0.0f,
                    spCanalZ(i) - spCanalR(i) * 0.30f)));
            }
            return path;
        };
        const auto cervFacet = facetPath(2, 6);
        addStructureBilateralExplicit(out, "facet_joint_capsule_cervical", "Cervical Facet Joint Capsule",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::Neck, restWorld,
            CharacterBoneId::Cervical3, cervFacet.front(),
            CharacterBoneId::Cervical7, cervFacet.back(),
            std::vector<glm::vec3>(cervFacet.begin() + 1, cervFacet.end() - 1),
            0.0012f, 0.0090f, 1.20f,
            true, "JointCapsule", "capsule", "cervical facet joints",
            "multifidus;rotatores", 0.12f);
        const auto thorFacet = facetPath(7, 18);
        addStructureBilateralExplicit(out, "facet_joint_capsule_thoracic", "Thoracic Facet Joint Capsule",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::Thorax, restWorld,
            CharacterBoneId::Thoracic1, thorFacet.front(),
            CharacterBoneId::Thoracic12, thorFacet.back(),
            std::vector<glm::vec3>(thorFacet.begin() + 1, thorFacet.end() - 1),
            0.0012f, 0.0090f, 1.20f,
            true, "JointCapsule", "capsule", "thoracic facet joints",
            "rotatores;multifidus", 0.12f);
        const auto lumFacet = facetPath(19, 23);
        addStructureBilateralExplicit(out, "facet_joint_capsule_lumbar", "Lumbar Facet Joint Capsule",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::Abdomen, restWorld,
            CharacterBoneId::Lumbar1, lumFacet.front(),
            CharacterBoneId::Lumbar5, lumFacet.back(),
            std::vector<glm::vec3>(lumFacet.begin() + 1, lumFacet.end() - 1),
            0.0013f, 0.0100f, 1.25f,
            true, "JointCapsule", "capsule", "lumbar facet joints",
            "multifidus;rotatores", 0.12f);
    }
    {
        const float invThor = 1.0f / CharacterSkeleton::statureScale();
        const auto thorDesign = [&](const glm::vec3& p) {
            return p * invThor;
        };
        const CharacterAnatomyProfile defaultProfile =
            CharacterAnatomyProfile::defaultHuman();
        const auto thoracic =
            CharacterThoracicCageLandmarks::build(skeleton, defaultProfile);
        const auto ribL = [&](int level) {
            return CharacterThoracicCageLandmarks::ribShape(
                thoracic, level, true);
        };
        const auto thorBone = [&](int level) {
            return thoracic.levels[static_cast<size_t>(level - 1)].vertebra;
        };
        const float tBase = thoracic.base;
        const float tDepth = thoracic.depthScale;

        for (int level = 1; level <= 12; ++level) {
            const auto rib = ribL(level);
            const auto& lev = thoracic.levels[static_cast<size_t>(level - 1)];
            const char* suffix = level == 1 ? "" : nullptr;
            (void)suffix;
            const std::string ltag = "_l" + std::to_string(level);

            // Costovertebral capsular/radiate ligament family: rib head/neck
            // to the corresponding vertebral body.
            const glm::vec3 cvA = rib.headCenter;
            const glm::vec3 cvB = lev.facetLeft +
                lev.x * (0.10f * lev.bodyW) +
                lev.z * (0.20f * lev.bodyD);
            const glm::vec3 cvG = glm::mix(cvA, cvB, 0.5f) -
                lev.z * (0.004f * tBase);
            const std::string cvId = level == 1
                ? std::string("costovertebral_ligament")
                : std::string("costovertebral_ligament") + ltag;
            const std::string cvDisp = level == 1
                ? std::string("Costovertebral Ligament")
                : std::string("Costovertebral Ligament T") +
                      std::to_string(level);
            addStructureBilateralExplicit(out, cvId.c_str(), cvDisp.c_str(),
                AnatomicalLayer::LigamentCapsule, CharacterRegion::Thorax,
                restWorld, rib.bone, thorDesign(cvA),
                thorBone(level), thorDesign(cvB),
                {thorDesign(cvG)}, 0.0015f, 0.0046f, 1.45f, true,
                "Ligament", "ligament", "costovertebral joint",
                "intercostales_interni", 0.08f);

            // Radiate ligament fanning from the rib head onto the body/disc
            // margin; reaches anterolaterally on the vertebral body.
            const glm::vec3 radA = rib.facetContact +
                lev.x * (-0.20f * lev.bodyW);
            const glm::vec3 radB = lev.center +
                lev.x * (0.40f * lev.bodyW) +
                lev.z * (0.40f * lev.bodyD) +
                lev.y * (0.10f * lev.bodyH);
            const glm::vec3 radG = glm::mix(radA, radB, 0.5f) -
                lev.y * (0.10f * lev.bodyH);
            const std::string radId = level == 1
                ? std::string("radiate_rib_ligament")
                : std::string("radiate_rib_ligament") + ltag;
            const std::string radDisp = level == 1
                ? std::string("Radiate Rib Ligament")
                : std::string("Radiate Rib Ligament T") +
                      std::to_string(level);
            addStructureBilateralExplicit(out, radId.c_str(), radDisp.c_str(),
                AnatomicalLayer::LigamentCapsule, CharacterRegion::Thorax,
                restWorld, rib.bone, thorDesign(radA),
                thorBone(level), thorDesign(radB),
                {thorDesign(radG)}, 0.0016f, 0.0052f, 1.35f, true,
                "Ligament", "ligament", "costovertebral joint",
                "intercostales_interni", 0.10f);

            // Intra-articular rib-head ligament: short cord within the
            // costovertebral joint between the two articular surfaces.
            const glm::vec3 intraA = rib.facetContact;
            const glm::vec3 intraB = lev.facetLeft +
                lev.z * (0.0022f * tBase);
            const glm::vec3 intraG = glm::mix(intraA, intraB, 0.5f);
            addStructureBilateralExplicit(out,
                (std::string("intra_articular_rib_head_ligament") +
                 ltag).c_str(),
                (std::string("Intra-Articular Rib Head Ligament T") +
                 std::to_string(level)).c_str(),
                AnatomicalLayer::LigamentCapsule, CharacterRegion::Thorax,
                restWorld, rib.bone, thorDesign(intraA),
                thorBone(level), thorDesign(intraB),
                {thorDesign(intraG)}, 0.0012f, 0.0032f, 1.50f, true,
                "Ligament", "ligament", "costovertebral joint",
                "intercostales_interni", 0.04f);
        }

        for (int level = 1; level <= 10; ++level) {
            const auto rib = ribL(level);
            const auto& lev = thoracic.levels[static_cast<size_t>(level - 1)];
            const std::string ltag = "_l" + std::to_string(level);
            // Costotransverse ligament: tubercle to transverse process facet.
            const glm::vec3 ctA = rib.tubercle;
            const glm::vec3 ctB = lev.transverseFacetLeft;
            const glm::vec3 ctG = glm::mix(ctA, ctB, 0.5f) -
                lev.z * (0.0020f * tBase);
            const std::string ctId = level == 1
                ? std::string("costotransverse_ligament")
                : std::string("costotransverse_ligament") + ltag;
            const std::string ctDisp = level == 1
                ? std::string("Costotransverse Ligament")
                : std::string("Costotransverse Ligament T") +
                      std::to_string(level);
            addStructureBilateralExplicit(out, ctId.c_str(), ctDisp.c_str(),
                AnatomicalLayer::LigamentCapsule, CharacterRegion::Thorax,
                restWorld, rib.bone, thorDesign(ctA),
                thorBone(level), thorDesign(ctB),
                {thorDesign(ctG)}, 0.0014f, 0.0044f, 1.45f, true,
                "Ligament", "ligament", "costotransverse joint",
                "intercostales_externi", 0.06f);

            // Lateral costotransverse ligament: tubercle to lateral TP tip.
            const glm::vec3 latA = rib.tubercle;
            const glm::vec3 latB = lev.transverseTipLeft +
                lev.x * (0.004f * tBase) +
                lev.z * (-0.0020f * tBase);
            const glm::vec3 latG = glm::mix(latA, latB, 0.5f) +
                lev.x * (0.003f * tBase);
            addStructureBilateralExplicit(out,
                (std::string("lateral_costotransverse_ligament") +
                 ltag).c_str(),
                (std::string("Lateral Costotransverse Ligament T") +
                 std::to_string(level)).c_str(),
                AnatomicalLayer::LigamentCapsule, CharacterRegion::Thorax,
                restWorld, rib.bone, thorDesign(latA),
                thorBone(level), thorDesign(latB),
                {thorDesign(latG)}, 0.0013f, 0.0040f, 1.40f, true,
                "Ligament", "ligament", "costotransverse joint",
                "intercostales_externi", 0.06f);

            // Superior costotransverse ligament: rib neck to TP of vertebra
            // above (C7 for T1; T(l-1) for levels 2-10).
            const glm::vec3 supA =
                glm::mix(rib.headCenter, rib.tubercle, 0.65f);
            glm::vec3 supB;
            CharacterBoneId supBone;
            if (level == 1) {
                const glm::vec3 c7(
                    restWorld[static_cast<size_t>(
                        CharacterBoneId::Cervical7)][3]);
                supB = c7 + glm::vec3(0.026f * tBase, -0.002f * tBase,
                                      -0.013f * tDepth);
                supBone = CharacterBoneId::Cervical7;
            } else {
                const auto& prev =
                    thoracic.levels[static_cast<size_t>(level - 2)];
                supB = prev.transverseTipLeft -
                    prev.z * (0.0030f * tBase);
                supBone = prev.vertebra;
            }
            const glm::vec3 supG = glm::mix(supA, supB, 0.5f) +
                lev.y * (0.0025f * tBase);
            addStructureBilateralExplicit(out,
                (std::string("superior_costotransverse_ligament") +
                 ltag).c_str(),
                (std::string("Superior Costotransverse Ligament T") +
                 std::to_string(level)).c_str(),
                AnatomicalLayer::LigamentCapsule, CharacterRegion::Thorax,
                restWorld, rib.bone, thorDesign(supA), supBone,
                thorDesign(supB), {thorDesign(supG)},
                0.0014f, 0.0042f, 1.35f, true,
                "Ligament", "ligament", "costotransverse joint",
                "intercostales_externi", 0.06f);
        }

        // First sternocostal joint: short primary synchondrosis capsule
        // between first costal cartilage and manubrium.
        {
            const auto rib1 = ribL(1);
            const glm::vec3 a = CharacterThoracicCageLandmarks::sampleCartilage(
                rib1, 0.88f);
            const glm::vec3 b = thoracic.notchLeft[0] +
                glm::vec3(0.002f * tBase, -0.001f * tBase,
                          -0.001f * tBase);
            addStructureBilateralExplicit(out, "first_sternocostal_joint",
                "First Sternocostal Joint Capsule",
                AnatomicalLayer::LigamentCapsule, CharacterRegion::Thorax,
                restWorld, rib1.bone, thorDesign(a),
                CharacterBoneId::Sternum, thorDesign(b),
                {thorDesign(glm::mix(a, b, 0.5f))},
                0.0017f, 0.0048f, 1.55f, true,
                "JointCapsule", "capsule", "first sternocostal joint",
                "pectoralis_major_sternocostal", 0.06f);
        }

        // Sternocostal radiate ligaments for ribs 2-7: fan from the sternal
        // end of each costal cartilage onto the anterior sternal surface.
        for (int level = 2; level <= 7; ++level) {
            const auto rib = ribL(level);
            const float ny = thoracic.notchY[static_cast<size_t>(level - 1)];
            const glm::vec3 a =
                CharacterThoracicCageLandmarks::sampleCartilage(rib, 0.84f);
            const glm::vec3 b(thoracic.notchLeft[static_cast<size_t>(level - 1)].x *
                                  0.55f,
                              ny + 0.001f * tBase,
                              thoracic.sternumZ + 0.0075f * tBase);
            const glm::vec3 g = glm::mix(a, b, 0.5f) +
                glm::vec3(0.0f, 0.0015f * tBase,
                          0.0015f * tDepth);
            addStructureBilateralExplicit(out,
                (std::string("sternocostal_radiate_ligament_l") +
                 std::to_string(level)).c_str(),
                (std::string("Sternocostal Radiate Ligament ") +
                 std::to_string(level)).c_str(),
                AnatomicalLayer::LigamentCapsule, CharacterRegion::Thorax,
                restWorld, rib.bone, thorDesign(a),
                CharacterBoneId::Sternum, thorDesign(b),
                {thorDesign(g)}, 0.0014f, 0.0046f, 1.40f, true,
                "Ligament", "ligament", "sternocostal joint",
                "pectoralis_major_sternocostal", 0.08f);
        }

        // Interchondral ligaments joining adjacent costal cartilages.
        const auto addInterchondral = [&](int lowerLevel, int upperLevel,
                                          float upperT, float lowerT) {
            const auto upper = ribL(upperLevel);
            const auto lower = ribL(lowerLevel);
            const glm::vec3 a =
                CharacterThoracicCageLandmarks::sampleCartilage(upper, upperT);
            const glm::vec3 b =
                CharacterThoracicCageLandmarks::sampleCartilage(lower, lowerT);
            const glm::vec3 g = glm::mix(a, b, 0.5f) +
                glm::vec3(0.0f, 0.0f, 0.0015f * tDepth);
            const std::string id =
                "interchondral_ligament_l" + std::to_string(upperLevel) +
                "_l" + std::to_string(lowerLevel);
            const std::string disp =
                "Interchondral Ligament " + std::to_string(upperLevel) +
                "-" + std::to_string(lowerLevel);
            addStructureBilateralExplicit(out, id.c_str(), disp.c_str(),
                AnatomicalLayer::LigamentCapsule, CharacterRegion::Thorax,
                restWorld, upper.bone, thorDesign(a),
                lower.bone, thorDesign(b), {thorDesign(g)},
                0.0012f, 0.0038f, 1.30f, true,
                "Ligament", "ligament", "interchondral joint",
                "intercostales_interni", 0.06f);
        };
        addInterchondral(7, 6, 0.80f, 0.68f);
        addInterchondral(8, 7, 0.62f, 0.25f);
        addInterchondral(9, 8, 0.62f, 0.25f);
        addInterchondral(10, 9, 0.62f, 0.25f);

        // Costoxiphoid ligament: seventh costal cartilage to lateral xiphoid.
        {
            const auto rib7 = ribL(7);
            const glm::vec3 a =
                CharacterThoracicCageLandmarks::sampleCartilage(rib7, 0.52f);
            const float xiphY = glm::mix(thoracic.bodyBottom,
                                         thoracic.xiphoidTipY, 0.36f);
            const float xiphZ = glm::mix(thoracic.sternumZ,
                                         thoracic.xiphoidTipPoint.z, 0.36f);
            const glm::vec3 b(0.0060f * tBase +
                                  thoracic.asymmetry * 0.0020f * tBase,
                              xiphY, xiphZ + 0.0015f * tBase);
            const glm::vec3 g = glm::mix(a, b, 0.5f) +
                glm::vec3(0.0f, 0.0f, 0.0030f * tDepth);
            addStructureBilateralExplicit(out, "costoxiphoid_ligament",
                "Costoxiphoid Ligament",
                AnatomicalLayer::LigamentCapsule, CharacterRegion::Thorax,
                restWorld, rib7.bone, thorDesign(a),
                CharacterBoneId::Sternum, thorDesign(b),
                {thorDesign(g)}, 0.0014f, 0.0044f, 1.35f, true,
                "Ligament", "ligament", "costoxiphoid joint",
                "transversus_thoracis", 0.08f);
        }

        // Manubriosternal and xiphisternal midline ligaments.
        {
            const float angleMid = thoracic.manubriumBottom -
                0.0020f * thoracic.lengthScale;
            const glm::vec3 ma(0.0f,
                               angleMid + 0.008f * thoracic.lengthScale,
                               thoracic.sternumZ + 0.0080f * tBase);
            const glm::vec3 mb(0.0f,
                               angleMid - 0.010f * thoracic.lengthScale,
                               thoracic.sternumZ + 0.0070f * tBase);
            const glm::vec3 mg(0.0f, angleMid,
                               thoracic.sternumZ + 0.0095f * tBase);
            addStructureMidlineExplicit(out, "fascia.manubriosternal_ligament",
                "Manubriosternal Ligament",
                AnatomicalLayer::LigamentCapsule, CharacterRegion::Thorax,
                restWorld, CharacterBoneId::Sternum, thorDesign(ma),
                CharacterBoneId::Sternum, thorDesign(mb),
                {thorDesign(mg)}, 0.0016f, 0.0050f, 1.45f, true,
                "Ligament", "ligament", "manubriosternal joint",
                "pectoralis_major_sternocostal", 0.06f);
            const glm::vec3 xa(0.0f,
                               thoracic.bodyBottom + 0.008f * thoracic.lengthScale,
                               thoracic.sternumZ + 0.0065f * tBase);
            const glm::vec3 xb(thoracic.asymmetry * 0.0015f * tBase,
                               thoracic.bodyBottom - 0.008f * thoracic.lengthScale,
                               thoracic.sternumZ + 0.0015f * tBase);
            const glm::vec3 xg(0.0f, thoracic.bodyBottom,
                               thoracic.sternumZ + 0.0045f * tBase);
            addStructureMidlineExplicit(out, "fascia.xiphisternal_ligament",
                "Xiphisternal Ligament",
                AnatomicalLayer::LigamentCapsule, CharacterRegion::Thorax,
                restWorld, CharacterBoneId::Sternum, thorDesign(xa),
                CharacterBoneId::Sternum, thorDesign(xb),
                {thorDesign(xg)}, 0.0015f, 0.0048f, 1.40f, true,
                "Ligament", "ligament", "xiphisternal joint",
                "transversus_thoracis", 0.06f);
        }
    }
    addStructureBilateralExplicit(out, "acromioclavicular_ligament", "Acromioclavicular Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftUpperArm, restWorld,
        CharacterBoneId::LeftScapula, {0.1700f, 1.5050f, -0.0300f}, CharacterBoneId::LeftClavicle, {0.1500f, 1.5050f, -0.0100f},
        {{0.1600f, 1.5050f, -0.0200f}}, 0.0020f, 0.0180f, 1.55f,
        true, "Ligament", "ligament", "acromioclavicular joint",
        "deltoid_lateral;trapezius", 0.12f);
    addStructureBilateralExplicit(out, "coracoclavicular_conoid", "Coracoclavicular Conoid Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftUpperArm, restWorld,
        CharacterBoneId::LeftScapula, {0.1650f, 1.4850f, 0.0200f}, CharacterBoneId::LeftClavicle, {0.1400f, 1.5050f, -0.0050f},
        {{0.1530f, 1.4950f, 0.0080f}}, 0.0018f, 0.0140f, 1.60f,
        true, "Ligament", "ligament", "coracoclavicular ligament",
        "pectoralis_minor", 0.12f);
    addStructureBilateralExplicit(out, "coracoclavicular_trapezoid", "Coracoclavicular Trapezoid Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftUpperArm, restWorld,
        CharacterBoneId::LeftScapula, {0.1650f, 1.4800f, 0.0100f}, CharacterBoneId::LeftClavicle, {0.1200f, 1.5000f, -0.0050f},
        {{0.1430f, 1.4900f, 0.0030f}}, 0.0018f, 0.0180f, 1.60f,
        true, "Ligament", "ligament", "coracoclavicular ligament",
        "pectoralis_minor", 0.12f);
    addStructureBilateralExplicit(out, "coracoacromial_ligament", "Coracoacromial Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftUpperArm, restWorld,
        CharacterBoneId::LeftScapula, {0.1650f, 1.4850f, 0.0250f}, CharacterBoneId::LeftScapula, {0.1750f, 1.5050f, -0.0200f},
        {{0.1700f, 1.4950f, 0.0020f}}, 0.0018f, 0.0180f, 1.55f,
        true, "Ligament", "ligament", "subacromial space",
        "deltoid_lateral", 0.12f);
    addStructureBilateralExplicit(out, "coracohumeral_ligament", "Coracohumeral Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftUpperArm, restWorld,
        CharacterBoneId::LeftScapula, {0.1650f, 1.4850f, 0.0250f}, CharacterBoneId::LeftHumerus, {0.2050f, 1.4650f, 0.0150f},
        {{0.1850f, 1.4750f, 0.0200f}}, 0.0016f, 0.0140f, 1.50f,
        true, "Ligament", "ligament", "rotator interval",
        "supraspinatus;subscapularis", 0.12f);
    addStructureBilateralExplicit(out, "glenohumeral_superior_ligament", "Superior Glenohumeral Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftUpperArm, restWorld,
        CharacterBoneId::LeftScapula, {0.1750f, 1.4850f, 0.0100f}, CharacterBoneId::LeftHumerus, {0.2080f, 1.4680f, 0.0150f},
        {{0.1900f, 1.4770f, 0.0120f}}, 0.0015f, 0.0100f, 1.50f,
        true, "Ligament", "ligament", "glenohumeral joint",
        "supraspinatus;subscapularis", 0.12f);
    addStructureBilateralExplicit(out, "glenohumeral_middle_ligament", "Middle Glenohumeral Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftUpperArm, restWorld,
        CharacterBoneId::LeftScapula, {0.1720f, 1.4620f, 0.0200f}, CharacterBoneId::LeftHumerus, {0.2050f, 1.4550f, 0.0150f},
        {{0.1880f, 1.4580f, 0.0180f}}, 0.0015f, 0.0100f, 1.50f,
        true, "Ligament", "ligament", "glenohumeral joint",
        "subscapularis", 0.12f);
    addStructureBilateralExplicit(out, "glenohumeral_inferior_ligament", "Inferior Glenohumeral Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftUpperArm, restWorld,
        CharacterBoneId::LeftScapula, {0.1700f, 1.4450f, 0.0220f}, CharacterBoneId::LeftHumerus, {0.2050f, 1.4350f, 0.0100f},
        {{0.1870f, 1.4400f, 0.0160f}}, 0.0016f, 0.0160f, 1.50f,
        true, "Ligament", "ligament", "glenohumeral joint",
        "teres_major;subscapularis", 0.12f);
    addStructureBilateralExplicit(out, "transverse_humeral_ligament", "Transverse Humeral Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftUpperArm, restWorld,
        CharacterBoneId::LeftHumerus, {0.1950f, 1.4650f, 0.0250f}, CharacterBoneId::LeftHumerus, {0.2050f, 1.4400f, 0.0150f},
        {{0.2000f, 1.4520f, 0.0200f}}, 0.0015f, 0.0120f, 1.45f,
        true, "Ligament", "ligament", "bicipital groove",
        "biceps_long_head", 0.12f);
    addStructureBilateralExplicit(out, "sternoclavicular_anterior_ligament", "Sternoclavicular Anterior Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::Thorax, restWorld,
        CharacterBoneId::Sternum, {0.0150f, 1.5050f, 0.0600f}, CharacterBoneId::LeftClavicle, {0.0600f, 1.5050f, 0.0450f},
        {{0.0380f, 1.5050f, 0.0530f}}, 0.0018f, 0.0160f, 1.50f,
        true, "Ligament", "ligament", "sternoclavicular joint",
        "sternocleidomastoid;pectoralis_major_clavicular", 0.12f);
    addStructureBilateralExplicit(out, "sternoclavicular_posterior_ligament", "Sternoclavicular Posterior Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::Thorax, restWorld,
        CharacterBoneId::Sternum, {0.0150f, 1.5050f, 0.0480f}, CharacterBoneId::LeftClavicle, {0.0600f, 1.5050f, 0.0320f},
        {{0.0380f, 1.5050f, 0.0400f}}, 0.0018f, 0.0140f, 1.50f,
        true, "Ligament", "ligament", "sternoclavicular joint",
        "sternocleidomastoid", 0.12f);
    addStructureBilateralExplicit(out, "costoclavicular_ligament", "Costoclavicular Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::Thorax, restWorld,
        CharacterBoneId::LeftRib1, {0.0450f, 1.4750f, 0.0350f}, CharacterBoneId::LeftClavicle, {0.0750f, 1.4950f, 0.0350f},
        {{0.0600f, 1.4850f, 0.0350f}}, 0.0018f, 0.0160f, 1.50f,
        true, "Ligament", "ligament", "costoclavicular space",
        "subclavius", 0.12f);
    addStructureBilateralExplicit(out, "interclavicular_ligament", "Interclavicular Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::Thorax, restWorld,
        CharacterBoneId::Sternum, {0.0150f, 1.5150f, 0.0400f}, CharacterBoneId::LeftClavicle, {0.0700f, 1.5100f, 0.0350f},
        {{0.0430f, 1.5120f, 0.0380f}}, 0.0018f, 0.0160f, 1.45f,
        true, "Ligament", "ligament", "jugular notch",
        "sternocleidomastoid", 0.12f);
    addStructureBilateralExplicit(out, "ulnar_collateral_anterior_ligament", "Anterior Ulnar Collateral Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftHumerus, {0.1850f, 1.2100f, 0.0120f}, CharacterBoneId::LeftUlna, {0.1900f, 1.1900f, 0.0100f},
        {{0.1880f, 1.2000f, 0.0110f}}, 0.0015f, 0.0100f, 1.55f,
        true, "Ligament", "ligament", "cubital tunnel",
        "forearm_flexor_carpi_ulnaris", 0.12f);
    addStructureBilateralExplicit(out, "ulnar_collateral_posterior_ligament", "Posterior Ulnar Collateral Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftHumerus, {0.1880f, 1.2080f, -0.0100f}, CharacterBoneId::LeftUlna, {0.1880f, 1.1920f, -0.0080f},
        {{0.1880f, 1.2000f, -0.0090f}}, 0.0014f, 0.0090f, 1.50f,
        true, "Ligament", "ligament", "cubital tunnel",
        "triceps_medial_head", 0.12f);
    addStructureBilateralExplicit(out, "radial_collateral_ligament", "Radial Collateral Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftHumerus, {0.2260f, 1.2080f, 0.0000f}, CharacterBoneId::LeftRadius, {0.2250f, 1.1900f, 0.0060f},
        {{0.2260f, 1.1990f, 0.0030f}}, 0.0016f, 0.0120f, 1.55f,
        true, "Ligament", "ligament", "elbow joint",
        "supinator", 0.12f);
    addStructureBilateralExplicit(out, "annular_radius_ligament", "Annular Ligament of Radius",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftRadius, {0.2180f, 1.2000f, 0.0040f}, CharacterBoneId::LeftUlna, {0.2050f, 1.1950f, 0.0060f},
        {{0.2120f, 1.1980f, 0.0050f}}, 0.0016f, 0.0150f, 1.60f,
        true, "Ligament", "ligament", "proximal radioulnar joint",
        "supinator", 0.12f);
    addStructureBilateralExplicit(out, "quadrate_ligament", "Quadrate Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftRadius, {0.2150f, 1.0320f, 0.0060f}, CharacterBoneId::LeftUlna, {0.1950f, 1.0340f, 0.0040f},
        {{0.2050f, 1.0330f, 0.0050f}}, 0.0012f, 0.0120f, 1.35f,
        true, "Ligament", "ligament", "distal radioulnar joint",
        "pronator_quadratus", 0.12f);
    addStructureBilateralExplicit(out, "interosseous_membrane_forearm", "Forearm Interosseous Membrane",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftRadius, {0.2200f, 1.1600f, 0.0020f}, CharacterBoneId::LeftUlna, {0.1970f, 1.1600f, 0.0020f},
        {{0.2080f, 1.1600f, 0.0020f}}, 0.0012f, 0.0300f, 1.45f,
        true, "Ligament", "membrane", "forearm compartments",
        "forearm_flexor_digitorum_profundus;supinator", 0.12f);
    addStructureBilateralExplicit(out, "radiocarpal_palmar_ligament", "Palmar Radiocarpal Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftRadius, {0.2150f, 0.9850f, 0.0120f}, CharacterBoneId::LeftCarpals, {0.2050f, 0.9500f, 0.0100f},
        {{0.2100f, 0.9680f, 0.0110f}}, 0.0014f, 0.0160f, 1.40f,
        true, "Ligament", "ligament", "radiocarpal joint",
        "forearm_flexor_carpi_radialis", 0.12f);
    addStructureBilateralExplicit(out, "radiocarpal_dorsal_ligament", "Dorsal Radiocarpal Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftRadius, {0.2180f, 0.9850f, -0.0100f}, CharacterBoneId::LeftCarpals, {0.2050f, 0.9500f, -0.0080f},
        {{0.2110f, 0.9680f, -0.0090f}}, 0.0014f, 0.0140f, 1.40f,
        true, "Ligament", "ligament", "radiocarpal joint",
        "forearm_extensor_digitorum", 0.12f);
    addStructureBilateralExplicit(out, "intercarpal_dorsal_ligament", "Dorsal Intercarpal Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftHand, restWorld,
        CharacterBoneId::LeftCarpals, {0.1900f, 0.9450f, -0.0100f}, CharacterBoneId::LeftCarpals, {0.2250f, 0.9400f, -0.0100f},
        {{0.2080f, 0.9430f, -0.0100f}}, 0.0012f, 0.0140f, 1.35f,
        true, "Ligament", "ligament", "midcarpal joint",
        "forearm_extensor_digitorum", 0.12f);
    addStructureBilateralExplicit(out, "intercarpal_palmar_ligament", "Palmar Intercarpal Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftHand, restWorld,
        CharacterBoneId::LeftCarpals, {0.1900f, 0.9430f, 0.0140f}, CharacterBoneId::LeftCarpals, {0.2250f, 0.9400f, 0.0140f},
        {{0.2080f, 0.9420f, 0.0140f}}, 0.0012f, 0.0160f, 1.35f,
        true, "Ligament", "ligament", "carpal tunnel",
        "forearm_flexor_digitorum_profundus", 0.12f);
    {
        const CharacterAnatomyProfile defaultPelvicProfile =
            CharacterAnatomyProfile::defaultHuman();
        const auto pel = CharacterPelvicGirdleLandmarks::build(
            skeleton, defaultPelvicProfile);
        const auto& il = pel.sides[0]; // left anatomical side (+x)
        const auto& sr = pel.sides[1];
        const float b = pel.base;
        const float zD = pel.zD;
        const auto sp = [&](float t, float lx, float lz) {
            return CharacterPelvicGirdleLandmarks::sacrumPoint(pel, t, lx, lz);
        };
        const glm::vec3 sacAla = pel.sacrumAlaLeft;
        const glm::vec3 sacAur = pel.sacrumAuricularLeft;
        const glm::vec3 sacPostSup = pel.sacrumPosteriorSuperiorLeft;
        const glm::vec3 sacPostLow = pel.sacrumPosteriorLowerLeft;
        // Bilateral sacroiliac ligament complex: anterior, interosseous and
        // posterior bands between the Task 05 sacrum auricular/alar surface
        // and the reconstructed iliac auricular/tuberosity region.
        const glm::vec3 siAnteriorA = sacAla + glm::vec3(0.0f, -0.006f * b,
                                                         0.010f * zD);
        const glm::vec3 siAnteriorB = il.auricularCenter +
            glm::vec3(il.sx * 0.006f * b, -0.004f * b, 0.012f * zD);
        addStructureBilateralExplicit(out, "sacroiliac_anterior_ligament",
            "Anterior Sacroiliac Ligament",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::Pelvis, restWorld,
            CharacterBoneId::Sacrum, design(siAnteriorA),
            CharacterBoneId::LeftIlium, design(siAnteriorB),
            {design(glm::mix(siAnteriorA, siAnteriorB, 0.5f) +
                    glm::vec3(il.sx * 0.003f * b, -0.002f * b, 0.004f * zD))},
            0.0017f, 0.0058f, 1.55f, true, "Ligament", "ligament",
            "sacroiliac joint", "psoas_major;iliacus", 0.10f);

        const glm::vec3 siInterA = sacAur + glm::vec3(0.0f, -0.001f * b, 0.0f);
        const glm::vec3 siInterB = il.auricularCenter +
            glm::vec3(il.sx * 0.003f * b, -0.001f * b, 0.0f);
        addStructureBilateralExplicit(out, "sacroiliac_interosseous_ligament",
            "Interosseous Sacroiliac Ligament",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::Pelvis, restWorld,
            CharacterBoneId::Sacrum, design(siInterA),
            CharacterBoneId::LeftIlium, design(siInterB),
            {design(glm::mix(siInterA, siInterB, 0.5f))},
            0.0016f, 0.0052f, 1.60f, true, "Ligament", "ligament",
            "sacroiliac joint", "iliacus", 0.06f);

        const glm::vec3 siPostA = sacPostSup;
        const glm::vec3 siPostB = il.iliacTuberosity;
        addStructureBilateralExplicit(out, "sacroiliac_posterior_ligament",
            "Posterior Sacroiliac Ligament",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::Pelvis, restWorld,
            CharacterBoneId::Sacrum, design(siPostA),
            CharacterBoneId::LeftIlium, design(siPostB),
            {design(glm::mix(siPostA, siPostB, 0.5f) +
                    glm::vec3(0.0f, 0.002f * b, -0.006f * zD))},
            0.0018f, 0.0062f, 1.55f, true, "Ligament", "ligament",
            "sacroiliac joint", "gluteus_maximus;erector_spinae", 0.12f);

        // Sacrotuberous ligament: sacral lower lateral border to ischial
        // tuberosity, bowed posteriorly to preserve the sciatic notch space.
        const glm::vec3 stA = sacPostLow;
        const glm::vec3 stB = il.ischialTuberosity +
            glm::vec3(il.sx * 0.002f * b, -0.001f * b, -0.003f * zD);
        addStructureBilateralExplicit(out, "sacrotuberous_ligament",
            "Sacrotuberous Ligament",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::Pelvis, restWorld,
            CharacterBoneId::Sacrum, design(stA),
            CharacterBoneId::LeftIschium, design(stB),
            {design(glm::mix(stA, stB, 0.35f) +
                    glm::vec3(il.sx * 0.004f * b, -0.008f * b, -0.020f * zD)),
             design(glm::mix(stA, stB, 0.70f) +
                    glm::vec3(il.sx * 0.003f * b, -0.006f * b, -0.012f * zD))},
            0.0019f, 0.0060f, 1.65f, false, "Ligament", "ligament",
            "sciatic foramina", "piriformis;gluteus_maximus;biceps_femoris",
            0.22f);

        // Sacrospinous ligament: sacral lateral border to ischial spine tip.
        const glm::vec3 ssA = sp(0.78f, 0.10f * pel.sacrumAlarSpan,
                                 -0.014f * pel.scale);
        const glm::vec3 ssB = il.ischialSpine;
        addStructureBilateralExplicit(out, "sacrospinous_ligament",
            "Sacrospinous Ligament",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::Pelvis, restWorld,
            CharacterBoneId::Sacrum, design(ssA),
            CharacterBoneId::LeftIschium, design(ssB),
            {design(glm::mix(ssA, ssB, 0.50f) +
                    glm::vec3(0.0f, -0.004f * b, -0.010f * zD))},
            0.0017f, 0.0054f, 1.65f, false, "Ligament", "ligament",
            "sciatic foramina", "coccygeus;obturator_internus", 0.18f);

        // Iliolumbar ligament: L5 transverse process to posterior ilium.
        const glm::vec3 ilA = pel.l5TransverseLeft;
        const glm::vec3 ilB = il.iliacTuberosity +
            glm::vec3(0.0f, 0.016f * b, -0.006f * zD);
        addStructureBilateralExplicit(out, "iliolumbar_ligament",
            "Iliolumbar Ligament",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::Pelvis, restWorld,
            CharacterBoneId::Lumbar5, design(ilA),
            CharacterBoneId::LeftIlium, design(ilB),
            {design(glm::mix(ilA, ilB, 0.50f) +
                    glm::vec3(il.sx * 0.006f * b, 0.003f * b, -0.004f * zD))},
            0.0018f, 0.0056f, 1.55f, true, "Ligament", "ligament",
            "lumbosacral junction", "psoas_major;quadratus_lumborum", 0.12f);

        // Superior pubic ligament: paired bands over the superior aspect of
        // the pubic symphysis from each pubic body to the midline disc.
        addStructureBilateralExplicit(out, "superior_pubic_ligament",
            "Superior Pubic Ligament",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::Pelvis, restWorld,
            CharacterBoneId::LeftPubis,
            design(il.pubicBodyCenter + glm::vec3(-il.sx * 0.003f * b,
                                                   0.014f * b, 0.005f * zD)),
            CharacterBoneId::Pelvis,
            design(pel.symphysisTop + glm::vec3(0.0f, 0.001f * b, 0.002f * zD)),
            {design(pel.symphysisTop +
                    glm::vec3(il.sx * 0.006f * b, 0.008f * b, 0.003f * zD))},
            0.0018f, 0.0058f, 1.45f, true, "Ligament", "ligament",
            "pubic symphysis", "rectus_abdominis;pyramidalis", 0.10f);

        // Arcuate (inferior) pubic ligament arching beneath the symphysis.
        addStructureMidlineExplicit(out, "fascia.arcuate_pubic_ligament",
            "Arcuate Pubic Ligament",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::Pelvis, restWorld,
            CharacterBoneId::LeftPubis,
            design(il.pubicBodyCenter + glm::vec3(-il.sx * 0.004f * b,
                                                   -0.012f * b,
                                                   -0.004f * zD)),
            CharacterBoneId::RightPubis,
            design(sr.pubicBodyCenter + glm::vec3(-sr.sx * 0.004f * b,
                                                   -0.012f * b,
                                                   -0.004f * zD)),
            {design(pel.symphysisBottom +
                    glm::vec3(0.0f, -0.021f * b, 0.002f * zD)),
             design(pel.symphysisBottom +
                    glm::vec3(0.0f, -0.027f * b, -0.001f * zD))},
            0.0020f, 0.0062f, 1.45f, false, "Ligament", "ligament",
            "pubic symphysis", "adductor_longus;gracilis;obturator_internus",
            0.24f);
    }
    {
        const CharacterAnatomyProfile pprof =
            CharacterAnatomyProfile::defaultHuman();
        const auto pel = CharacterPelvicGirdleLandmarks::build(
            skeleton, pprof);
        const auto& il = pel.sides[0];
        const float b = pel.base;
        const float zD = pel.zD;
        const glm::vec3 ingA = il.asis;
        const glm::vec3 ingB = il.pubicTubercle;
        addStructureBilateralExplicit(out, "inguinal_ligament",
            "Inguinal Ligament",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::Pelvis, restWorld,
            CharacterBoneId::LeftIlium, design(ingA),
            CharacterBoneId::LeftPubis, design(ingB),
            {design(glm::mix(ingA, ingB, 0.35f) +
                    glm::vec3(-il.sx * 0.004f * b, 0.006f * b, 0.008f * zD)),
             design(glm::mix(ingA, ingB, 0.70f) +
                    glm::vec3(-il.sx * 0.003f * b, 0.004f * b, 0.005f * zD))},
            0.0018f, 0.0065f, 1.50f, false, "Ligament", "ligament",
            "inguinal canal", "iliopsoas;rectus_abdominis", 0.14f);
        // Preserve the existing hip-capsule ligament IDs with pelvic endpoints
        // attached to the reconstructed acetabular rim/ischium/pubis; the
        // femoral endpoints remain the established femur anchors.
        addStructureBilateralExplicit(out, "iliofemoral_ligament",
            "Iliofemoral Ligament",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftThigh, restWorld,
            CharacterBoneId::LeftIlium, design(il.aiis),
            CharacterBoneId::LeftFemur, {0.1050f, 0.9050f, 0.0200f},
            {design(glm::mix(il.aiis, il.femoralHeadCenter +
                    glm::vec3(il.sx * 0.006f * b, -0.012f * b, 0.012f * zD),
                    0.5f))},
            0.0020f, 0.0220f, 1.65f, true, "Ligament", "ligament",
            "hip joint", "iliopsoas;rectus_femoris", 0.12f);
        addStructureBilateralExplicit(out, "pubofemoral_ligament",
            "Pubofemoral Ligament",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftThigh, restWorld,
            CharacterBoneId::LeftPubis, design(il.iliopubicEminence),
            CharacterBoneId::LeftFemur, {0.0950f, 0.9000f, 0.0250f},
            {design(glm::mix(il.iliopubicEminence, il.femoralHeadCenter +
                    glm::vec3(il.sx * 0.006f * b, -0.010f * b, 0.012f * zD),
                    0.5f))},
            0.0018f, 0.0180f, 1.60f, true, "Ligament", "ligament",
            "hip joint", "pectineus;obturator_externus", 0.12f);
        addStructureBilateralExplicit(out, "ischiofemoral_ligament",
            "Ischiofemoral Ligament",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftThigh, restWorld,
            CharacterBoneId::LeftIschium,
            design(il.acetabularPosteriorRim +
                   glm::vec3(-il.sx * 0.004f * b, -0.006f * b, -0.002f * zD)),
            CharacterBoneId::LeftFemur, {0.1050f, 0.9150f, -0.0200f},
            {design(glm::mix(il.acetabularPosteriorRim, il.femoralHeadCenter +
                    glm::vec3(il.sx * 0.006f * b, -0.004f * b, -0.010f * zD),
                    0.5f))},
            0.0018f, 0.0200f, 1.60f, true, "Ligament", "ligament",
            "hip joint", "quadratus_femoris;obturator_externus", 0.12f);
        addStructureBilateralExplicit(out, "ligamentum_teres_femur",
            "Ligament of Head of Femur",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftThigh, restWorld,
            CharacterBoneId::LeftPubis,
            design(il.acetabularInferiorPubisRim),
            CharacterBoneId::LeftFemur, {0.0950f, 0.9150f, 0.0100f},
            {design(il.femoralHeadCenter)},
            0.0012f, 0.0080f, 1.30f, true, "Ligament", "ligament",
            "hip joint", "iliopsoas", 0.10f);
        addStructureBilateralExplicit(out, "transverse_acetabular_ligament",
            "Transverse Acetabular Ligament",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftThigh, restWorld,
            CharacterBoneId::LeftIschium,
            design(il.acetabularInferiorIschiumRim),
            CharacterBoneId::LeftPubis,
            design(il.acetabularInferiorPubisRim),
            {design(il.acetabularNotch +
                    glm::vec3(il.sx * 0.001f * b, -0.004f * b, 0.0f))},
            0.0014f, 0.0100f, 1.45f, true, "Ligament", "ligament",
            "acetabular notch", "obturator_externus", 0.14f);
    }
    addStructureBilateralExplicit(out, "patellar_ligament", "Patellar Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftLowerLeg, restWorld,
        CharacterBoneId::LeftPatella, {0.0900f, 0.5000f, 0.0550f}, CharacterBoneId::LeftTibia, {0.0900f, 0.4400f, 0.0450f},
        {{0.0900f, 0.4700f, 0.0510f}}, 0.0028f, 0.0260f, 1.65f,
        true, "Ligament", "ligament", "knee extensor mechanism",
        "rectus_femoris", 0.12f);
    addStructureBilateralExplicit(out, "oblique_popliteal_ligament", "Oblique Popliteal Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftThigh, restWorld,
        CharacterBoneId::LeftTibia, {0.0700f, 0.5000f, -0.0300f}, CharacterBoneId::LeftFemur, {0.1000f, 0.5250f, -0.0300f},
        {{0.0850f, 0.5120f, -0.0320f}}, 0.0016f, 0.0200f, 1.45f,
        true, "Ligament", "ligament", "popliteal fossa",
        "semimembranosus", 0.12f);
    addStructureBilateralExplicit(out, "arcuate_popliteal_ligament", "Arcuate Popliteal Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftLowerLeg, restWorld,
        CharacterBoneId::LeftFibula, {0.1150f, 0.4900f, -0.0250f}, CharacterBoneId::LeftFemur, {0.1050f, 0.5250f, -0.0300f},
        {{0.1100f, 0.5070f, -0.0280f}}, 0.0016f, 0.0160f, 1.45f,
        true, "Ligament", "ligament", "popliteal fossa",
        "biceps_femoris_long_head", 0.12f);
    addStructureBilateralExplicit(out, "transverse_knee_ligament", "Transverse Knee Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftLowerLeg, restWorld,
        CharacterBoneId::LeftTibia, {0.0700f, 0.5000f, 0.0350f}, CharacterBoneId::LeftTibia, {0.1050f, 0.5000f, 0.0350f},
        {{0.0880f, 0.5000f, 0.0400f}}, 0.0014f, 0.0120f, 1.35f,
        true, "Ligament", "ligament", "knee menisci",
        "rectus_femoris", 0.12f);
    addStructureBilateralExplicit(out, "medial_meniscus_anterior_attachment", "Medial Meniscus Anterior Attachment",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftLowerLeg, restWorld,
        CharacterBoneId::LeftTibia, {0.0700f, 0.5000f, 0.0400f}, CharacterBoneId::LeftTibia, {0.0900f, 0.4950f, 0.0500f},
        {{0.0800f, 0.4970f, 0.0450f}}, 0.0014f, 0.0100f, 1.30f,
        true, "Ligament", "ligament", "knee meniscus",
        "semimembranosus", 0.12f);
    addStructureBilateralExplicit(out, "lateral_meniscus_anterior_attachment", "Lateral Meniscus Anterior Attachment",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftLowerLeg, restWorld,
        CharacterBoneId::LeftTibia, {0.1100f, 0.5000f, 0.0400f}, CharacterBoneId::LeftFibula, {0.1180f, 0.4920f, 0.0300f},
        {{0.1140f, 0.4960f, 0.0350f}}, 0.0014f, 0.0100f, 1.30f,
        true, "Ligament", "ligament", "knee meniscus",
        "biceps_femoris_short_head", 0.12f);
    addStructureBilateralExplicit(out, "meniscofemoral_ligament", "Meniscofemoral Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftLowerLeg, restWorld,
        CharacterBoneId::LeftTibia, {0.0850f, 0.5000f, -0.0200f}, CharacterBoneId::LeftFemur, {0.0950f, 0.5250f, -0.0200f},
        {{0.0900f, 0.5120f, -0.0200f}}, 0.0013f, 0.0100f, 1.35f,
        true, "Ligament", "ligament", "knee meniscus",
        "semimembranosus", 0.12f);
    addStructureBilateralExplicit(out, "tibionavicular_ligament", "Tibionavicular Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftFoot, restWorld,
        CharacterBoneId::LeftTibia, {0.0750f, 0.0950f, 0.0100f}, CharacterBoneId::LeftNavicular, {0.0850f, 0.0700f, 0.0200f},
        {{0.0800f, 0.0820f, 0.0150f}}, 0.0014f, 0.0120f, 1.45f,
        true, "Ligament", "ligament", "medial ankle",
        "tibialis_posterior", 0.12f);
    addStructureBilateralExplicit(out, "tibiocalcaneal_ligament", "Tibiocalcaneal Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftFoot, restWorld,
        CharacterBoneId::LeftTibia, {0.0720f, 0.0900f, -0.0050f}, CharacterBoneId::LeftCalcaneus, {0.0850f, 0.0650f, -0.0200f},
        {{0.0780f, 0.0770f, -0.0120f}}, 0.0014f, 0.0120f, 1.45f,
        true, "Ligament", "ligament", "medial ankle",
        "tibialis_posterior", 0.12f);
    addStructureBilateralExplicit(out, "anterior_tibiotalar_ligament", "Anterior Tibiotalar Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftFoot, restWorld,
        CharacterBoneId::LeftTibia, {0.0880f, 0.1100f, 0.0100f}, CharacterBoneId::LeftTalus, {0.0950f, 0.0800f, 0.0200f},
        {{0.0920f, 0.0950f, 0.0150f}}, 0.0014f, 0.0120f, 1.45f,
        true, "Ligament", "ligament", "ankle joint",
        "tibialis_anterior", 0.12f);
    addStructureBilateralExplicit(out, "posterior_tibiotalar_ligament", "Posterior Tibiotalar Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftFoot, restWorld,
        CharacterBoneId::LeftTibia, {0.0900f, 0.0950f, -0.0150f}, CharacterBoneId::LeftTalus, {0.0980f, 0.0700f, -0.0250f},
        {{0.0940f, 0.0820f, -0.0200f}}, 0.0014f, 0.0120f, 1.45f,
        true, "Ligament", "ligament", "ankle joint",
        "flexor_hallucis_longus", 0.12f);
    addStructureBilateralExplicit(out, "anterior_talofibular_ligament", "Anterior Talofibular Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftFoot, restWorld,
        CharacterBoneId::LeftFibula, {0.1150f, 0.0850f, -0.0050f}, CharacterBoneId::LeftTalus, {0.1000f, 0.0700f, 0.0100f},
        {{0.1080f, 0.0770f, 0.0020f}}, 0.0014f, 0.0100f, 1.45f,
        true, "Ligament", "ligament", "lateral ankle",
        "peroneus_brevis", 0.12f);
    addStructureBilateralExplicit(out, "posterior_talofibular_ligament", "Posterior Talofibular Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftFoot, restWorld,
        CharacterBoneId::LeftFibula, {0.1180f, 0.0850f, -0.0200f}, CharacterBoneId::LeftTalus, {0.1020f, 0.0680f, -0.0180f},
        {{0.1100f, 0.0760f, -0.0190f}}, 0.0014f, 0.0100f, 1.45f,
        true, "Ligament", "ligament", "lateral ankle",
        "flexor_hallucis_longus", 0.12f);
    addStructureBilateralExplicit(out, "calcaneofibular_ligament", "Calcaneofibular Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftFoot, restWorld,
        CharacterBoneId::LeftFibula, {0.1200f, 0.0800f, -0.0100f}, CharacterBoneId::LeftCalcaneus, {0.1100f, 0.0450f, -0.0250f},
        {{0.1150f, 0.0620f, -0.0180f}}, 0.0014f, 0.0100f, 1.45f,
        true, "Ligament", "ligament", "lateral ankle",
        "peroneus_brevis", 0.12f);
    addStructureBilateralExplicit(out, "anterior_tibiofibular_syndesmosis", "Anterior Inferior Tibiofibular Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftLowerLeg, restWorld,
        CharacterBoneId::LeftTibia, {0.0950f, 0.1000f, 0.0100f}, CharacterBoneId::LeftFibula, {0.1150f, 0.0950f, 0.0050f},
        {{0.1050f, 0.0980f, 0.0080f}}, 0.0015f, 0.0140f, 1.55f,
        true, "Ligament", "ligament", "tibiofibular syndesmosis",
        "tibialis_anterior", 0.12f);
    addStructureBilateralExplicit(out, "posterior_tibiofibular_syndesmosis", "Posterior Inferior Tibiofibular Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftLowerLeg, restWorld,
        CharacterBoneId::LeftTibia, {0.0950f, 0.0900f, -0.0150f}, CharacterBoneId::LeftFibula, {0.1150f, 0.0850f, -0.0150f},
        {{0.1050f, 0.0880f, -0.0150f}}, 0.0015f, 0.0140f, 1.55f,
        true, "Ligament", "ligament", "tibiofibular syndesmosis",
        "flexor_hallucis_longus", 0.12f);
    addStructureBilateralExplicit(out, "interosseous_membrane_leg", "Leg Interosseous Membrane",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftLowerLeg, restWorld,
        CharacterBoneId::LeftTibia, {0.0900f, 0.4300f, 0.0000f}, CharacterBoneId::LeftFibula, {0.1200f, 0.4300f, 0.0000f},
        {{0.1050f, 0.4300f, 0.0000f}}, 0.0012f, 0.0240f, 1.45f,
        true, "Ligament", "membrane", "crural compartments",
        "tibialis_posterior;extensor_digitorum_longus", 0.12f);
    addStructureBilateralExplicit(out, "spring_ligament", "Plantar Calcaneonavicular (Spring) Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftFoot, restWorld,
        CharacterBoneId::LeftCalcaneus, {0.0850f, 0.0350f, -0.0100f}, CharacterBoneId::LeftNavicular, {0.0800f, 0.0500f, 0.0300f},
        {{0.0820f, 0.0420f, 0.0120f}}, 0.0016f, 0.0180f, 1.55f,
        true, "Ligament", "ligament", "talocalcaneonavicular joint",
        "tibialis_posterior", 0.12f);
    addStructureBilateralExplicit(out, "long_plantar_ligament", "Long Plantar Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftFoot, restWorld,
        CharacterBoneId::LeftCalcaneus, {0.0950f, 0.0300f, -0.0200f}, CharacterBoneId::LeftCuboid, {0.1050f, 0.0300f, 0.0200f},
        {{0.1000f, 0.0280f, 0.0000f}}, 0.0015f, 0.0180f, 1.50f,
        true, "Ligament", "ligament", "plantar foot",
        "flexor_digitorum_brevis", 0.12f);
    addStructureBilateralExplicit(out, "short_plantar_ligament", "Short Plantar Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftFoot, restWorld,
        CharacterBoneId::LeftCalcaneus, {0.0980f, 0.0300f, -0.0100f}, CharacterBoneId::LeftCuboid, {0.1050f, 0.0300f, 0.0200f},
        {{0.1010f, 0.0290f, 0.0050f}}, 0.0014f, 0.0160f, 1.45f,
        true, "Ligament", "ligament", "plantar foot",
        "flexor_digitorum_brevis", 0.12f);
    addStructureBilateralExplicit(out, "talocalcaneal_interosseous_ligament", "Talocalcaneal Interosseous Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftFoot, restWorld,
        CharacterBoneId::LeftTalus, {0.0950f, 0.0600f, -0.0050f}, CharacterBoneId::LeftCalcaneus, {0.0950f, 0.0450f, -0.0100f},
        {{0.0950f, 0.0520f, -0.0080f}}, 0.0014f, 0.0120f, 1.45f,
        true, "Ligament", "ligament", "subtalar joint",
        "flexor_hallucis_longus", 0.12f);
    addStructureBilateralExplicit(out, "dorsal_talonavicular_ligament", "Dorsal Talonavicular Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftFoot, restWorld,
        CharacterBoneId::LeftTalus, {0.0900f, 0.0650f, 0.0300f}, CharacterBoneId::LeftNavicular, {0.0880f, 0.0600f, 0.0450f},
        {{0.0890f, 0.0620f, 0.0380f}}, 0.0013f, 0.0120f, 1.40f,
        true, "Ligament", "ligament", "midtarsal joint",
        "tibialis_anterior", 0.12f);
    addStructureBilateralExplicit(out, "dorsal_calcaneocuboid_ligament", "Dorsal Calcaneocuboid Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftFoot, restWorld,
        CharacterBoneId::LeftCalcaneus, {0.1080f, 0.0550f, 0.0200f}, CharacterBoneId::LeftCuboid, {0.1100f, 0.0500f, 0.0400f},
        {{0.1090f, 0.0520f, 0.0300f}}, 0.0013f, 0.0120f, 1.40f,
        true, "Ligament", "ligament", "midtarsal joint",
        "extensor_digitorum_brevis", 0.12f);
    addStructureBilateralExplicit(out, "lisfranc_ligament", "Lisfranc Tarsometatarsal Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftFoot, restWorld,
        CharacterBoneId::LeftMedialCuneiform, {0.0750f, 0.0400f, 0.0500f}, CharacterBoneId::LeftMetatarsal2, {0.0850f, 0.0380f, 0.0600f},
        {{0.0800f, 0.0390f, 0.0550f}}, 0.0014f, 0.0100f, 1.45f,
        true, "Ligament", "ligament", "midfoot",
        "tibialis_anterior", 0.12f);
    addStructureBilateralExplicit(out, "plantar_tarsometatarsal_ligament", "Plantar Tarsometatarsal Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftFoot, restWorld,
        CharacterBoneId::LeftMedialCuneiform, {0.0750f, 0.0280f, 0.0500f}, CharacterBoneId::LeftMetatarsal2, {0.0850f, 0.0270f, 0.0600f},
        {{0.0800f, 0.0270f, 0.0550f}}, 0.0013f, 0.0120f, 1.40f,
        true, "Ligament", "ligament", "plantar foot",
        "flexor_hallucis_longus", 0.12f);
    addStructureBilateralExplicit(out, "deep_transverse_metatarsal_ligament", "Deep Transverse Metatarsal Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftFootToes, restWorld,
        CharacterBoneId::LeftMetatarsal2, {0.0850f, 0.0260f, 0.0750f}, CharacterBoneId::LeftMetatarsal3, {0.0980f, 0.0260f, 0.0750f},
        {{0.0910f, 0.0260f, 0.0750f}}, 0.0012f, 0.0100f, 1.35f,
        true, "Ligament", "ligament", "forefoot",
        "lumbricals_pedis", 0.12f);
    addStructureMidlineExplicit(out, "fascia.epicranial_aponeurosis", "Epicranial Aponeurosis",
        AnatomicalLayer::FasciaDeep, CharacterRegion::Head, restWorld,
        CharacterBoneId::Skull, {0.0000f, 1.8350f, 0.0700f}, CharacterBoneId::Skull, {0.0000f, 1.8200f, -0.0750f},
        {{0.0000f, 1.8550f, 0.0300f}, {0.0000f, 1.8550f, -0.0300f}}, 0.0016f, 0.0900f, 1.20f,
        false, "Aponeurosis", "aponeurosis", "scalp",
        "frontalis;occipitalis", 0.12f);
    addStructureMidlineExplicit(out, "fascia.linea_alba", "Linea Alba",
        AnatomicalLayer::FasciaDeep, CharacterRegion::Abdomen, restWorld,
        CharacterBoneId::Pelvis, {0.0000f, 0.9800f, 0.0950f}, CharacterBoneId::Sternum, {0.0000f, 1.3600f, 0.1000f},
        {{0.0000f, 1.1700f, 0.0980f}}, 0.0018f, 0.0140f, 1.35f,
        false, "Aponeurosis", "aponeurosis", "anterior abdominal midline",
        "rectus_abdominis;obliques_external", 0.12f);
    {
        std::vector<glm::vec3> allPath, pllPath, flavumPath, supraPath, interPath;
        // Sacral origin (S1/S2 anterior and posterior body surfaces).
        const glm::vec3 sacAnt = spSacrumPoint(0.12f, 0.0f, 0.016f);
        const glm::vec3 sacPost = spSacrumPoint(0.12f, 0.0f, -0.019f);
        const glm::vec3 sacCanal = spSacrumPoint(0.12f, 0.0f, -0.024f);
        allPath.push_back(design(sacAnt));
        pllPath.push_back(design(sacPost));
        flavumPath.push_back(design(sacCanal));
        supraPath.push_back(design(spSacrumPoint(0.10f, 0.0f, -0.030f)));
        interPath.push_back(design(spSacrumPoint(0.10f, 0.0f, -0.025f)));
        for (size_t i = 23; i >= 1; --i) {
            allPath.push_back(design(spPoint(
                i, 0.0f, 0.0f, 0.5f * spDepthAt(i) + 0.0015f)));
            pllPath.push_back(design(spPoint(
                i, 0.0f, 0.0f, -(0.5f * spDepthAt(i) + 0.0012f))));
            flavumPath.push_back(design(spPoint(
                i, 0.0f, 0.0f, spCanalZ(i) - spCanalR(i) - 0.0040f)));
            supraPath.push_back(design(spSpinTip(i)));
            interPath.push_back(design(spPoint(
                i, 0.0f, 0.0f, spCanalZ(i) - 2.0f * spCanalR(i) -
                                    0.45f * spSpinLen(i))));
        }
        const glm::vec3 c1Ant = spPoint(0, 0.0f, 0.0f, 0.0190f);
        const glm::vec3 c1Post = spPoint(0, 0.0f, 0.0f, 0.0115f);
        allPath.push_back(design(c1Ant));
        pllPath.push_back(design(c1Post));
        // ALL, PLL, ligamentum flavum: long regional sweeps.
        addStructureMidlineExplicit(out, "fascia.all_spine", "Anterior Longitudinal Ligament",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::Thorax, restWorld,
            CharacterBoneId::Sacrum, allPath.front(),
            CharacterBoneId::Cervical1, allPath.back(),
            std::vector<glm::vec3>(allPath.begin() + 1, allPath.end() - 1),
            0.0020f, 0.0200f, 1.65f,
            true, "Ligament", "ligament", "anterior vertebral bodies",
            "longus_colli;iliopsoas", 0.12f);
        addStructureMidlineExplicit(out, "fascia.pll_spine", "Posterior Longitudinal Ligament",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::Thorax, restWorld,
            CharacterBoneId::Sacrum, pllPath.front(),
            CharacterBoneId::Cervical1, pllPath.back(),
            std::vector<glm::vec3>(pllPath.begin() + 1, pllPath.end() - 1),
            0.0018f, 0.0140f, 1.65f,
            true, "Ligament", "ligament", "posterior vertebral bodies/anterior canal",
            "multifidus", 0.12f);
        addStructureMidlineExplicit(out, "fascia.ligamentum_flavum", "Ligamentum Flavum",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::Thorax, restWorld,
            CharacterBoneId::Sacrum, flavumPath.front(),
            CharacterBoneId::Cervical2, flavumPath.back(),
            std::vector<glm::vec3>(flavumPath.begin() + 1, flavumPath.end() - 1),
            0.0017f, 0.0220f, 1.60f,
            true, "Ligament", "ligament", "posterior vertebral canal",
            "rotatores;multifidus", 0.12f);
        // supraPath order: 0 sacrum, 1..5 L5..L1, 6..17 T12..T1, 18..23 C7..C2.
        addStructureMidlineExplicit(out, "fascia.supraspinous_ligament", "Supraspinous Ligament",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::Thorax, restWorld,
            CharacterBoneId::Sacrum, supraPath.front(),
            CharacterBoneId::Cervical7, supraPath[18],
            std::vector<glm::vec3>(supraPath.begin() + 1, supraPath.begin() + 18),
            0.0018f, 0.0160f, 1.55f,
            true, "Ligament", "ligament", "posterior spinous tips",
            "spinalis", 0.12f);
        addStructureMidlineExplicit(out, "fascia.interspinous_ligament", "Interspinous Ligament",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::Thorax, restWorld,
            CharacterBoneId::Sacrum, interPath.front(),
            CharacterBoneId::Cervical2, interPath.back(),
            std::vector<glm::vec3>(interPath.begin() + 1, interPath.end() - 1),
            0.0016f, 0.0180f, 1.50f,
            true, "Ligament", "ligament", "posterior interspinous spaces",
            "spinalis", 0.12f);
        // Nuchal ligament: external occipital protuberance to C7 spinous process.
        std::vector<glm::vec3> nuchalPath;
        const glm::vec3 occiput(0.0f, 1.6420f, -0.0700f);
        nuchalPath.push_back(design(occiput));
        for (size_t i = 2; i <= 6; ++i)
            nuchalPath.push_back(design(spSpinTip(i)));
        addStructureMidlineExplicit(out, "fascia.nuchal_ligament", "Nuchal Ligament",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::Neck, restWorld,
            CharacterBoneId::Skull, nuchalPath.front(),
            CharacterBoneId::Cervical7, nuchalPath.back(),
            std::vector<glm::vec3>(nuchalPath.begin() + 1, nuchalPath.end() - 1),
            0.0020f, 0.0240f, 1.50f,
            true, "Ligament", "ligament", "posterior neck",
            "trapezius;splenius_capitis", 0.12f);
        // Craniovertebral ligaments updated against atlas/axis geometry.
        const glm::vec3 transL = spPoint(0, 0.0100f, 0.0f, 0.0010f);
        const glm::vec3 transR = spPoint(0, -0.0100f, 0.0f, 0.0010f);
        addStructureMidlineExplicit(out, "fascia.transverse_atlas_ligament", "Transverse Ligament of Atlas",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::Neck, restWorld,
            CharacterBoneId::Cervical1, design(transL),
            CharacterBoneId::Cervical1, design(transR),
            {design(spPoint(0, 0.0f, 0.0f, 0.0005f))},
            0.0018f, 0.0180f, 1.60f,
            true, "Ligament", "ligament", "craniovertebral junction",
            "longus_capitis", 0.12f);
        const glm::vec3 densTip = spC[1] + glm::vec3(0.0f, 0.0070f, 0.0f) +
                                  spZ[1] * 0.0010f;
        const glm::vec3 clivus = glm::vec3(0.0f, 1.5920f, 0.0010f);
        addStructureMidlineExplicit(out, "fascia.apical_dens_ligament", "Apical Ligament of Dens",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::Neck, restWorld,
            CharacterBoneId::Cervical2, design(densTip),
            CharacterBoneId::Skull, design(clivus),
            {design(glm::mix(densTip, clivus, 0.5f))},
            0.0013f, 0.0080f, 1.35f,
            true, "Ligament", "ligament", "craniovertebral junction",
            "longus_capitis", 0.12f);
        const glm::vec3 tectorC2 = spPoint(1, 0.0f, 0.0f,
            -(0.5f * spDepthAt(1) + 0.0020f));
        const glm::vec3 tectorSkull(0.0f, 1.5950f, -0.0060f);
        addStructureMidlineExplicit(out, "fascia.tectorial_membrane", "Tectorial Membrane",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::Neck, restWorld,
            CharacterBoneId::Cervical2, design(tectorC2),
            CharacterBoneId::Skull, design(tectorSkull),
            {design(glm::mix(tectorC2, tectorSkull, 0.5f))},
            0.0017f, 0.0220f, 1.50f,
            true, "Ligament", "membrane", "craniovertebral junction",
            "longus_colli", 0.12f);
    }
    addStructureMidlineExplicit(out, "fascia.pretracheal_fascia", "Pretracheal Fascia",
        AnatomicalLayer::FasciaDeep, CharacterRegion::Neck, restWorld,
        CharacterBoneId::Skull, {0.0000f, 1.6000f, 0.0500f}, CharacterBoneId::Sternum, {0.0000f, 1.4700f, 0.0700f},
        {{0.0000f, 1.5350f, 0.0600f}}, 0.0016f, 0.0500f, 1.10f,
        true, "DeepFascia", "sheet", "visceral neck space",
        "sternothyroideus;sternohyoideus", 0.12f);
    addStructureMidlineExplicit(out, "fascia.prevertebral_fascia", "Prevertebral Fascia",
        AnatomicalLayer::FasciaDeep, CharacterRegion::Neck, restWorld,
        CharacterBoneId::Skull, {0.0000f, 1.6600f, -0.0300f}, CharacterBoneId::Thoracic2, {0.0000f, 1.3800f, -0.0600f},
        {{0.0000f, 1.5300f, -0.0450f}, {0.0000f, 1.4500f, -0.0500f}}, 0.0016f, 0.0700f, 1.15f,
        true, "DeepFascia", "sheet", "prevertebral space",
        "longus_capitis;longus_colli", 0.12f);
    addStructureMidlineExplicit(out, "fascia.clavipectoral_coracoid_band", "Costocoracoid Membrane",
        AnatomicalLayer::FasciaDeep, CharacterRegion::Thorax, restWorld,
        CharacterBoneId::Sternum, {0.0000f, 1.4800f, 0.0600f}, CharacterBoneId::Sternum, {0.0000f, 1.4900f, 0.0450f},
        {{0.0000f, 1.4860f, 0.0520f}}, 0.0013f, 0.0400f, 1.05f,
        true, "DeepFascia", "sheet", "axillary passage",
        "pectoralis_minor", 0.12f);
    {
        const auto& s = shoulderLayout.sides[0];
        const float inv = 1.0f / CharacterSkeleton::statureScale();
        const auto ds = [&](const glm::vec3& p) { return p * inv; };
        addStructureBilateralExplicit(out,
            "acromioclavicular_inferior_ligament",
            "Acromioclavicular Inferior Ligament",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::Thorax,
            restWorld, CharacterBoneId::LeftScapula,
            ds(s.acromionFacet), CharacterBoneId::LeftClavicle,
            ds(s.acromialFacet),
            {ds(glm::mix(s.acromionFacet, s.acromialFacet, 0.5f) +
                glm::vec3(0.0f, -0.005f, 0.0f))},
            0.0022f, 0.0070f, 1.50f, true, "Ligament", "ligament_bundle",
            "acromioclavicular joint", "deltoid_lateral;supraspinatus",
            0.10f);
        addStructureBilateralExplicit(out,
            "superior_transverse_scapular_ligament",
            "Superior Transverse Scapular Ligament",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::Thorax,
            restWorld, CharacterBoneId::LeftScapula,
            ds(s.superiorBorderMid), CharacterBoneId::LeftScapula,
            ds(s.superiorBorderLateral),
            {ds(s.suprascapularNotch + glm::vec3(0.0f, 0.005f, 0.0f))},
            0.0020f, 0.0060f, 1.35f, false, "Ligament", "ligament_bundle",
            "suprascapular notch", "supraspinatus;subscapularis", 0.10f);
    }
        // ── Task 08 wrist/hand ligament additions (refined below) ──────────
    addStructureBilateralExplicit(out, "radial_collateral_wrist_ligament", "Radial Collateral Wrist Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftRadius, {0.2180f, 0.9750f, 0.0f}, CharacterBoneId::LeftScaphoid, {0.2070f, 0.8150f, 0.0030f},
        {{0.2120f, 0.8950f, 0.0020f}}, 0.0016f, 0.0070f, 1.45f,
        true, "Ligament", "ligament_bundle", "radiocarpal joint",
        "brachioradialis;forearm_extensor_carpi_radialis_longus", 0.10f);
    addStructureBilateralExplicit(out, "ulnar_collateral_wrist_ligament", "Ulnar Collateral Wrist Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftUlna, {0.1900f, 0.9700f, -0.0040f}, CharacterBoneId::LeftTriquetrum, {0.1800f, 0.8060f, -0.0020f},
        {{0.1850f, 0.8900f, -0.0030f}}, 0.0016f, 0.0070f, 1.40f,
        true, "Ligament", "ligament_bundle", "radiocarpal joint",
        "forearm_flexor_carpi_ulnaris;forearm_extensor_carpi_ulnaris", 0.10f);
    addStructureBilateralExplicit(out, "scapholunate_interosseous_ligament", "Scapholunate Interosseous Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftHand, restWorld,
        CharacterBoneId::LeftScaphoid, {0.2070f, 0.8100f, 0.0030f}, CharacterBoneId::LeftLunate, {0.1930f, 0.8070f, 0.0040f},
        {{0.2000f, 0.8085f, 0.0035f}}, 0.0018f, 0.0070f, 1.50f,
        true, "Ligament", "ligament_bundle", "midcarpal joint",
        "forearm_flexor_carpi_radialis", 0.10f);
    addStructureBilateralExplicit(out, "lunotriquetral_interosseous_ligament", "Lunotriquetral Interosseous Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftHand, restWorld,
        CharacterBoneId::LeftLunate, {0.1930f, 0.8070f, 0.0040f}, CharacterBoneId::LeftTriquetrum, {0.1800f, 0.8060f, -0.0020f},
        {{0.1865f, 0.8065f, 0.0010f}}, 0.0016f, 0.0060f, 1.45f,
        true, "Ligament", "ligament_bundle", "midcarpal joint",
        "forearm_extensor_carpi_ulnaris", 0.10f);
    addStructureBilateralExplicit(out, "tfcc_disc_ligament", "Triangular Fibrocartilage Complex Disc Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftHand, restWorld,
        CharacterBoneId::LeftRadius, {0.2050f, 0.8400f, 0.0000f}, CharacterBoneId::LeftUlna, {0.1850f, 0.8280f, -0.0030f},
        {{0.1950f, 0.8320f, -0.0015f}}, 0.0020f, 0.0110f, 1.35f,
        true, "Ligament", "ligament_bundle", "distal radioulnar joint",
        "pronator_quadratus", 0.12f);
    addStructureBilateralExplicit(out, "carpometacarpal_ligament", "Carpometacarpal Stabilizing Ligament",
        AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftHand, restWorld,
        CharacterBoneId::LeftTrapezoid, {0.2010f, 0.7880f, 0.0060f}, CharacterBoneId::LeftMetacarpal2, {0.2235f, 0.8020f, 0.0038f},
        {{0.2120f, 0.7920f, 0.0045f}}, 0.0016f, 0.0100f, 1.35f,
        true, "Ligament", "ligament_bundle", "carpometacarpal joint",
        "forearm_extensor_carpi_radialis_longus", 0.12f);
    const auto lowerLimbLayout = CharacterLowerLimbLandmarks::build(
        skeleton, CharacterAnatomyProfile::defaultHuman());
    {
        const auto& ls = lowerLimbLayout.sides[0];
        const float inv = 1.0f / CharacterSkeleton::statureScale();
        const auto ds = [&](const glm::vec3& p) { return p * inv; };
        addStructureBilateralExplicit(out, "anterior_cruciate_ligament",
            "Anterior Cruciate Ligament",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftLowerLeg,
            restWorld, CharacterBoneId::LeftTibia, ds(ls.aclOrigin),
            CharacterBoneId::LeftFemur, ds(ls.aclInsertion),
            {ds(glm::mix(ls.aclOrigin, ls.aclInsertion, 0.5f))},
            0.0022f, 0.0100f, 1.65f, true, "Ligament", "ligament_bundle",
            "intercondylar knee", "rectus_femoris;popliteus", 0.12f);
        addStructureBilateralExplicit(out, "posterior_cruciate_ligament",
            "Posterior Cruciate Ligament",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftLowerLeg,
            restWorld, CharacterBoneId::LeftTibia, ds(ls.pclOrigin),
            CharacterBoneId::LeftFemur, ds(ls.pclInsertion),
            {ds(glm::mix(ls.pclOrigin, ls.pclInsertion, 0.5f))},
            0.0024f, 0.0110f, 1.65f, true, "Ligament", "ligament_bundle",
            "intercondylar knee", "popliteus;semimembranosus", 0.12f);
        addStructureBilateralExplicit(out, "medial_collateral_ligament",
            "Medial Collateral Ligament",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftLowerLeg,
            restWorld, CharacterBoneId::LeftFemur, ds(ls.mclOrigin),
            CharacterBoneId::LeftTibia, ds(ls.mclInsertion),
            {ds(glm::mix(ls.mclOrigin, ls.mclInsertion, 0.5f) +
                glm::vec3(-ls.sx * 0.004f * ls.sx, 0.0f, 0.002f))},
            0.0022f, 0.0110f, 1.55f, true, "Ligament", "ligament_bundle",
            "medial knee", "sartorius;gracilis;semitendinosus", 0.12f);
        addStructureBilateralExplicit(out, "lateral_collateral_ligament",
            "Lateral Collateral Ligament (Fibular Collateral)",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftLowerLeg,
            restWorld, CharacterBoneId::LeftFemur, ds(ls.lclOrigin),
            CharacterBoneId::LeftFibula, ds(ls.lclInsertion),
            {ds(glm::mix(ls.lclOrigin, ls.lclInsertion, 0.5f) +
                glm::vec3(ls.sx * 0.004f, 0.0f, 0.0f))},
            0.0020f, 0.0090f, 1.55f, true, "Ligament", "ligament_bundle",
            "lateral knee", "biceps_femoris", 0.12f);
        addStructureBilateralExplicit(out, "medial_patellar_retinaculum",
            "Medial Patellar Retinaculum",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftLowerLeg,
            restWorld, CharacterBoneId::LeftPatella, ds(ls.medialRetinaculumStart),
            CharacterBoneId::LeftTibia, ds(ls.medialRetinaculumEnd),
            {ds(glm::mix(ls.medialRetinaculumStart, ls.medialRetinaculumEnd, 0.5f) +
                glm::vec3(0.0f, 0.0f, 0.004f))},
            0.0018f, 0.0180f, 1.45f, true, "Retinaculum", "retinaculum",
            "patellofemoral joint", "vastus_medialis", 0.12f);
        addStructureBilateralExplicit(out, "lateral_patellar_retinaculum",
            "Lateral Patellar Retinaculum",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftLowerLeg,
            restWorld, CharacterBoneId::LeftPatella, ds(ls.lateralRetinaculumStart),
            CharacterBoneId::LeftTibia, ds(ls.lateralRetinaculumEnd),
            {ds(glm::mix(ls.lateralRetinaculumStart, ls.lateralRetinaculumEnd, 0.5f) +
                glm::vec3(0.0f, 0.0f, 0.004f))},
            0.0018f, 0.0180f, 1.45f, true, "Retinaculum", "retinaculum",
            "patellofemoral joint", "vastus_lateralis", 0.12f);
        addStructureBilateralExplicit(out, "medial_meniscus_posterior_attachment",
            "Medial Meniscus Posterior Attachment",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftLowerLeg,
            restWorld, CharacterBoneId::LeftTibia, ds(ls.medialMeniscusCenter),
            CharacterBoneId::LeftTibia, ds(ls.medialMeniscusPosteriorRoot),
            {ds(glm::mix(ls.medialMeniscusCenter, ls.medialMeniscusPosteriorRoot, 0.5f))},
            0.0014f, 0.0080f, 1.35f, true, "Ligament", "ligament_bundle",
            "knee meniscus", "semimembranosus", 0.12f);
        addStructureBilateralExplicit(out, "lateral_meniscus_posterior_attachment",
            "Lateral Meniscus Posterior Attachment",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftLowerLeg,
            restWorld, CharacterBoneId::LeftTibia, ds(ls.lateralMeniscusCenter),
            CharacterBoneId::LeftTibia, ds(ls.lateralMeniscusPosteriorRoot),
            {ds(glm::mix(ls.lateralMeniscusCenter, ls.lateralMeniscusPosteriorRoot, 0.5f))},
            0.0014f, 0.0080f, 1.35f, true, "Ligament", "ligament_bundle",
            "knee meniscus", "popliteus", 0.12f);
        addStructureBilateralExplicit(out, "metatarsophalangeal_capsule",
            "Metatarsophalangeal Joint Capsule",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftFootToes,
            restWorld, CharacterBoneId::LeftMetatarsal3, ds(ls.mtpCenters[2]),
            CharacterBoneId::LeftToe3Proximal, ds(ls.pipCenters[2]),
            {ds(glm::mix(ls.mtpCenters[2], ls.pipCenters[2], 0.5f))},
            0.0014f, 0.0120f, 1.35f, true, "JointCapsule", "capsule",
            "forefoot", "lumbricals_pedis;plantar_interossei", 0.12f);
        addStructureBilateralExplicit(out, "interphalangeal_capsule",
            "Interphalangeal Joint Capsule",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftFootToes,
            restWorld, CharacterBoneId::LeftToe3Proximal, ds(ls.pipCenters[2]),
            CharacterBoneId::LeftToe3Middle, ds(ls.dipCenters[2]),
            {ds(glm::mix(ls.pipCenters[2], ls.dipCenters[2], 0.5f))},
            0.0012f, 0.0080f, 1.30f, true, "JointCapsule", "capsule",
            "forefoot", "flexor_digitorum_brevis", 0.12f);
        addStructureBilateralExplicit(out, "superior_extensor_retinaculum_leg",
            "Superior Extensor Retinaculum of Leg",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftLowerLeg,
            restWorld, CharacterBoneId::LeftTibia, ds(ls.tibialShaft[4]),
            CharacterBoneId::LeftFibula, ds(ls.fibularShaft[4]),
            {ds(ls.distalTibiofibularSyndesmosis)},
            0.0020f, 0.0180f, 1.45f, true, "Retinaculum", "retinaculum",
            "anterior ankle compartment", "tibialis_anterior;extensor_digitorum_longus", 0.12f);
        addStructureBilateralExplicit(out, "inferior_extensor_retinaculum_leg",
            "Inferior Extensor Retinaculum of Leg",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftFoot,
            restWorld, CharacterBoneId::LeftTibia, ds(ls.medialMalleolus),
            CharacterBoneId::LeftCalcaneus, ds(ls.calcanealCuboidFacet),
            {ds(ls.dorsalFootCenter)},
            0.0020f, 0.0180f, 1.45f, true, "Retinaculum", "retinaculum",
            "dorsal ankle compartment", "tibialis_anterior;extensor_digitorum_longus", 0.12f);
        addStructureBilateralExplicit(out, "flexor_retinaculum_leg",
            "Flexor Retinaculum of Leg",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftFoot,
            restWorld, CharacterBoneId::LeftTibia, ds(ls.medialMalleolus),
            CharacterBoneId::LeftCalcaneus, ds(ls.calcanealTuberosityMedial),
            {ds(ls.sustentaculumTali)},
            0.0020f, 0.0180f, 1.50f, true, "Retinaculum", "retinaculum",
            "tarsal tunnel", "tibialis_posterior;flexor_hallucis_longus;flexor_digitorum_longus", 0.12f);
        addStructureBilateralExplicit(out, "fibular_retinaculum",
            "Superior Fibular Retinaculum",
            AnatomicalLayer::LigamentCapsule, CharacterRegion::LeftFoot,
            restWorld, CharacterBoneId::LeftFibula, ds(ls.lateralMalleolusTip),
            CharacterBoneId::LeftCalcaneus, ds(ls.calcanealTuberosityLateral),
            {ds(glm::mix(ls.lateralMalleolusTip, ls.calcanealTuberosityLateral, 0.5f))},
            0.0018f, 0.0140f, 1.45f, true, "Retinaculum", "retinaculum",
            "lateral ankle compartment", "peroneus_longus;peroneus_brevis", 0.12f);
    }
    refineShoulderGirdleFascia(out, restWorld, shoulderLayout);
    const auto upperLimbLayout = CharacterUpperLimbLandmarks::build(
        skeleton, CharacterAnatomyProfile::defaultHuman());
    refineUpperLimbFascia(out, restWorld, upperLimbLayout);
    refineLowerLimbFascia(out, restWorld, lowerLimbLayout);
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
