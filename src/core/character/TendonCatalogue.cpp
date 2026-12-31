#include "src/core/character/TendonCatalogue.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/CharacterAnatomyProfile.hpp"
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
        case CharacterRegion::LeftThumb: return CharacterRegion::RightThumb;
        case CharacterRegion::LeftIndexFinger:
            return CharacterRegion::RightIndexFinger;
        case CharacterRegion::LeftMiddleFinger:
            return CharacterRegion::RightMiddleFinger;
        case CharacterRegion::LeftRingFinger:
            return CharacterRegion::RightRingFinger;
        case CharacterRegion::LeftLittleFinger:
            return CharacterRegion::RightLittleFinger;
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

std::vector<glm::vec3> makePath(const glm::vec3& origin,
                                const glm::vec3& insertion,
                                const glm::vec3& bow, int samples = 5) {
    std::vector<glm::vec3> path;
    path.reserve(static_cast<size_t>(samples));
    for (int i = 0; i < samples; ++i) {
        const float t = samples > 1
            ? static_cast<float>(i) / static_cast<float>(samples - 1)
            : 0.0f;
        glm::vec3 p = glm::mix(origin, insertion, t);
        p += bow * std::sin(glm::pi<float>() * t);
        path.push_back(p);
    }
    return path;
}

std::string tendonSide(const std::string& id) {
    if (id.size() >= 5 && id.compare(id.size() - 5, 5, ".left") == 0)
        return "left";
    if (id.size() >= 6 && id.compare(id.size() - 6, 6, ".right") == 0)
        return "right";
    return "midline";
}

std::vector<std::string> splitNames(const std::string& text) {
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

std::vector<std::string> tendonMuscles(const std::string& relatedMuscle) {
    if (relatedMuscle == "gastrocnemius_soleus")
        return {"gastrocnemius_medialis", "gastrocnemius_lateralis", "soleus"};
    if (relatedMuscle == "quadriceps")
        return {"rectus_femoris", "vastus_lateralis", "vastus_medialis",
                "vastus_intermedius"};
    if (relatedMuscle == "triceps_brachii")
        return {"triceps_long_head", "triceps_lateral_head", "triceps_medial_head"};
    if (relatedMuscle == "plantar_fascia")
        return {"flexor_digitorum_brevis", "abductor_hallucis"};
    auto names = splitNames(relatedMuscle);
    if (names.empty()) names.push_back("skeletal_muscle");
    return names;
}

std::string tendonPassage(const std::string& id) {
    if (id.find("flexor_carpi_ulnaris") != std::string::npos)
        return "cubital tunnel";
    if (id.find("finger_flexor") != std::string::npos ||
        id.find("wrist_flexor") != std::string::npos ||
        id.find("flexor_carpi") != std::string::npos ||
        id.find("palmaris_longus") != std::string::npos ||
        id.find("flexor_digitorum") != std::string::npos ||
        id.find("flexor_pollicis_longus") != std::string::npos)
        return "carpal tunnel";
    if (id.find("finger_extensor") != std::string::npos ||
        id.find("wrist_extensor") != std::string::npos ||
        id.find("extensor_") != std::string::npos ||
        id.find("abductor_pollicis_longus") != std::string::npos ||
        id.find("extensor_indicis") != std::string::npos)
        return "wrist extensor compartment";
    if (id.find("biceps_long_head") != std::string::npos)
        return "bicipital groove";
    if (id.find("biceps") != std::string::npos ||
        id.find("triceps") != std::string::npos)
        return "cubital fossa / olecranon";
    if (id.find("supraspinatus") != std::string::npos ||
        id.find("infraspinatus") != std::string::npos ||
        id.find("subscapularis") != std::string::npos ||
        id.find("teres_minor") != std::string::npos)
        return "subacromial space";
    if (id.find("achilles") != std::string::npos)
        return "posterior ankle";
    if (id.find("patellar") != std::string::npos ||
        id.find("quadriceps") != std::string::npos)
        return "knee extensor mechanism";
    if (id.find("plantar") != std::string::npos)
        return "plantar foot";
    if (id.find("tibialis_posterior") != std::string::npos ||
        id.find("flexor_hallucis") != std::string::npos ||
        id.find("flexor_digitorum_longus") != std::string::npos)
        return "tarsal tunnel";
    if (id.find("fibularis") != std::string::npos ||
        id.find("peroneus") != std::string::npos)
        return "lateral ankle compartment";
    if (id.find("iliopsoas") != std::string::npos ||
        id.find("iliacus") != std::string::npos)
        return "femoral triangle";
    if (id.find("adductor_magnus") != std::string::npos)
        return "adductor canal";
    if (id.find("semitendinosus") != std::string::npos ||
        id.find("semimembranosus") != std::string::npos ||
        id.find("biceps_femoris") != std::string::npos ||
        id.find("plantaris") != std::string::npos)
        return "popliteal fossa";
    if (id.find("rectus_tendinous") != std::string::npos)
        return "rectus sheath";
    if (id.find("piriformis") != std::string::npos)
        return "greater sciatic foramen";
    if (id.find("obturator_internus") != std::string::npos)
        return "lesser sciatic foramen";
    if (id.find("gluteus") != std::string::npos)
        return "peritrochanteric space";
    return "musculotendinous insertion";
}

std::string tendonGeometryKind(const std::string& id, bool wrapsJoint) {
    if (id.find("finger_") != std::string::npos) return "flattened_cord";
    if (id.find("achilles") != std::string::npos ||
        id.find("patellar") != std::string::npos ||
        id.find("quadriceps") != std::string::npos ||
        (id.find("biceps") != std::string::npos &&
         id.find("head") == std::string::npos))
        return "flattened_cord";
    if (id.find("oblique") != std::string::npos ||
        id.find("intersection") != std::string::npos)
        return "flat_tendon";
    return wrapsJoint ? "flattened_cord" : "cord";
}

void addOne(std::vector<TendonDefinition>& out, const std::string& id,
            const std::string& display, const std::string& relatedMuscle,
            CharacterRegion region,
            const std::array<glm::mat4, kCharacterBoneCount>& restWorld,
            CharacterBoneId originBone, const glm::vec3& originWorld,
            CharacterBoneId insertionBone, const glm::vec3& insertionWorld,
            const std::vector<glm::vec3>& path, float radius, float restTension,
            float stiffness, bool wrapsJoint) {
    TendonDefinition def;
    def.id = id;
    def.displayName = display;
    def.relatedMuscle = relatedMuscle;
    def.region = region;
    def.layer = AnatomicalLayer::Tendon;
    def.originBone = originBone;
    def.insertionBone = insertionBone;
    const bool alreadyCalibrated =
        id.rfind("tendon.finger_", 0) == 0;
    const float scale = CharacterSkeleton::statureScale();
    glm::vec3 calibratedOrigin = originWorld;
    glm::vec3 calibratedInsertion = insertionWorld;
    std::vector<glm::vec3> calibratedPath = path;
    if (!alreadyCalibrated) {
        calibratedOrigin =
            CharacterSkeleton::calibratedRestPoint(originBone, originWorld);
        calibratedInsertion =
            CharacterSkeleton::calibratedRestPoint(insertionBone, insertionWorld);
        for (glm::vec3& p : calibratedPath)
            p = CharacterSkeleton::calibratedRegionPoint(region, p);
        if (!calibratedPath.empty()) {
            calibratedPath.front() = calibratedOrigin;
            calibratedPath.back() = calibratedInsertion;
        }
    }
    def.originLocal = toBoneLocal(restWorld, originBone, calibratedOrigin);
    def.insertionLocal = toBoneLocal(restWorld, insertionBone, calibratedInsertion);
    def.restPath = std::move(calibratedPath);
    def.radius = radius * scale;
    def.restTension = restTension;
    def.stretchStiffness = stiffness;
    def.wrapsJoint = wrapsJoint;
    def.classification = ConnectiveTissueClass::Tendon;
    def.side = tendonSide(id);
    def.attachmentDescription =
        std::string("proximal attachment at ") +
        characterBoneDisplayName(originBone) + " to distal attachment at " +
        characterBoneDisplayName(insertionBone);
    def.associatedBones.push_back(originBone);
    if (insertionBone != originBone) def.associatedBones.push_back(insertionBone);
    def.associatedMuscles = tendonMuscles(relatedMuscle);
    def.geometryKind = tendonGeometryKind(id, wrapsJoint);
    def.fiberOrientation =
        def.geometryKind == "flat_tendon" || def.geometryKind == "flattened_cord"
            ? "parallel longitudinal collagen bundles in a flattened cross-section"
            : "longitudinal collagen bundles following the centreline";
    def.passage = tendonPassage(id);
    def.deformationBehavior =
        "bone-fixed proximal/distal endpoints; glissile along the wrapped "
        "trajectory with tension-scaled cross-section and preserved attachment";
    def.flattening = 0.72f;
    def.proximalScale = 1.12f;
    def.distalScale = 0.82f;
    out.push_back(std::move(def));
}

std::vector<glm::vec3> anatomicalTendonPath(const std::string& base,
                                           const glm::vec3& origin,
                                           const glm::vec3& insertion,
                                           const glm::vec3& bow) {
    auto path = [&](std::initializer_list<glm::vec3> guides) {
        std::vector<glm::vec3> out;
        out.push_back(origin);
        for (const glm::vec3& g : guides) out.push_back(g);
        out.push_back(insertion);
        return out;
    };
    if (base == "achilles")
        return path({{0.09f, 0.27f, -0.060f}, {0.09f, 0.20f, -0.064f},
                     {0.092f, 0.13f, -0.060f}, {0.092f, 0.08f, -0.056f}});
    if (base == "biceps")
        return path({{0.218f, 1.225f, 0.030f}, {0.224f, 1.205f, 0.026f}});
    if (base == "triceps")
        return path({{0.206f, 1.235f, -0.038f}, {0.202f, 1.21f, -0.034f}});
    if (base == "patellar")
        return path({{0.09f, 0.475f, 0.054f}, {0.09f, 0.455f, 0.049f}});
    if (base == "quadriceps")
        return path({{0.09f, 0.57f, 0.045f}, {0.09f, 0.54f, 0.053f}});
    if (base == "wrist_flexor_bundle")
        return path({{0.198f, 1.01f, 0.020f}, {0.204f, 0.98f, 0.016f},
                     {0.209f, 0.955f, 0.010f}});
    if (base == "wrist_extensor_bundle")
        return path({{0.224f, 1.01f, -0.022f}, {0.216f, 0.98f, -0.022f},
                     {0.210f, 0.96f, -0.018f}});
    if (base == "supraspinatus")
        return path({{0.165f, 1.495f, -0.012f}, {0.19f, 1.485f, -0.005f},
                     {0.208f, 1.477f, 0.0f}});
    if (base == "infraspinatus")
        return path({{0.172f, 1.447f, -0.056f}, {0.194f, 1.454f, -0.034f},
                     {0.208f, 1.459f, -0.022f}});
    if (base == "subscapularis")
        return path({{0.152f, 1.44f, 0.018f}, {0.176f, 1.452f, 0.022f},
                     {0.192f, 1.46f, 0.024f}});
    if (base == "teres_minor")
        return path({{0.188f, 1.425f, -0.052f}, {0.204f, 1.44f, -0.034f}});
    if (base == "biceps_long_head")
        return path({{0.168f, 1.465f, 0.018f}, {0.178f, 1.44f, 0.032f},
                     {0.184f, 1.416f, 0.030f}});
    if (base == "plantar_fascia_tendon")
        return path({{0.09f, 0.030f, -0.010f}, {0.092f, 0.024f, 0.022f}});
    return makePath(origin, insertion, bow);
}

void addBilateral(std::vector<TendonDefinition>& out, const char* base,
                  const char* display, const char* relatedMuscle,
                  CharacterRegion regionLeft,
                  const std::array<glm::mat4, kCharacterBoneCount>& restWorld,
                  CharacterBoneId originBoneLeft, const glm::vec3& originWorld,
                  CharacterBoneId insertionBoneLeft,
                  const glm::vec3& insertionWorld, const glm::vec3& bow,
                  float radius, float restTension, float stiffness,
                  bool wrapsJoint, int samples = 5) {
    std::vector<glm::vec3> leftPath =
        anatomicalTendonPath(base, originWorld, insertionWorld, bow);
    addOne(out, std::string("tendon.") + base + ".left",
           std::string(display) + " Left", relatedMuscle, regionLeft,
           restWorld, originBoneLeft, originWorld, insertionBoneLeft,
           insertionWorld, leftPath, radius, restTension, stiffness,
           wrapsJoint);
    std::vector<glm::vec3> rightPath;
    rightPath.reserve(leftPath.size());
    for (const glm::vec3& p : leftPath) rightPath.push_back(mirrorPoint(p));
    addOne(out, std::string("tendon.") + base + ".right",
           std::string(display) + " Right", relatedMuscle,
           mirrorRegion(regionLeft), restWorld, mirrorBone(originBoneLeft),
           mirrorPoint(originWorld), mirrorBone(insertionBoneLeft),
           mirrorPoint(insertionWorld), rightPath, radius, restTension,
           stiffness, wrapsJoint);
}

struct DigitBones {
    CharacterBoneId metacarpal;
    CharacterBoneId proximal;
    CharacterBoneId middle;
    CharacterBoneId distal;
    const char* digitName;
    CharacterRegion leftRegion;
};

void addFingerTendons(std::vector<TendonDefinition>& out,
                      const std::array<glm::mat4, kCharacterBoneCount>& restWorld,
                      bool leftSide) {
    // Digit order: thumb, index, middle, ring, little. For the thumb the
    // "middle" slot is unused; tendons run carpal -> proximal -> distal.
    const DigitBones leftDigits[5] = {
        {CharacterBoneId::LeftMetacarpal1, CharacterBoneId::LeftThumbProximal,
         CharacterBoneId::LeftThumbDistal, CharacterBoneId::LeftThumbDistal,
         "thumb", CharacterRegion::LeftThumb},
        {CharacterBoneId::LeftMetacarpal2, CharacterBoneId::LeftIndexProximal,
         CharacterBoneId::LeftIndexMiddle, CharacterBoneId::LeftIndexDistal,
         "index", CharacterRegion::LeftIndexFinger},
        {CharacterBoneId::LeftMetacarpal3, CharacterBoneId::LeftMiddleProximal,
         CharacterBoneId::LeftMiddleMiddle, CharacterBoneId::LeftMiddleDistal,
         "middle", CharacterRegion::LeftMiddleFinger},
        {CharacterBoneId::LeftMetacarpal4, CharacterBoneId::LeftRingProximal,
         CharacterBoneId::LeftRingMiddle, CharacterBoneId::LeftRingDistal,
         "ring", CharacterRegion::LeftRingFinger},
        {CharacterBoneId::LeftMetacarpal5, CharacterBoneId::LeftLittleProximal,
         CharacterBoneId::LeftLittleMiddle, CharacterBoneId::LeftLittleDistal,
         "little", CharacterRegion::LeftLittleFinger},
    };
    const char* sideTag = leftSide ? "Left" : "Right";
    for (const DigitBones& digit : leftDigits) {
        const auto worldOf = [&](CharacterBoneId bone) {
            return glm::vec3(restWorld[static_cast<size_t>(bone)][3]);
        };
        const auto mirrorIf = [&](CharacterBoneId bone) {
            return leftSide ? bone : mirrorBone(bone);
        };
        const CharacterRegion region = leftSide ? digit.leftRegion
                                                : mirrorRegion(digit.leftRegion);
        const CharacterBoneId proximal = mirrorIf(digit.proximal);
        const CharacterBoneId middle = mirrorIf(digit.middle);
        const CharacterBoneId distal = mirrorIf(digit.distal);
        const CharacterBoneId carpals = leftSide ? CharacterBoneId::LeftCarpals
                                                 : CharacterBoneId::RightCarpals;
        const glm::vec3 carpalWorld = worldOf(carpals);
        const glm::vec3 proximalBase = worldOf(proximal);
        const glm::vec3 middleBase = worldOf(middle);
        const glm::vec3 distalBase = worldOf(distal);
        const bool thumb = std::string(digit.digitName) == "thumb";
        const float palmarZ = thumb ? 0.016f : 0.012f;
        const float dorsalZ = -0.010f;
        // Flexor tendon: palmar side, wrapping carpal tunnel and each joint.
        {
            const glm::vec3 origin = carpalWorld + glm::vec3(0.0f, 0.01f, palmarZ);
            const glm::vec3 insertion = distalBase + glm::vec3(0.0f, -0.012f, palmarZ);
            std::vector<glm::vec3> path = {origin,
                                           proximalBase + glm::vec3(0.0f, 0.02f, palmarZ),
                                           proximalBase + glm::vec3(0.0f, -0.01f, palmarZ + 0.004f)};
            if (!thumb) {
                path.push_back(middleBase + glm::vec3(0.0f, 0.0f, palmarZ + 0.004f));
            }
            path.push_back(distalBase + glm::vec3(0.0f, 0.0f, palmarZ + 0.002f));
            path.push_back(insertion);
            addOne(out, std::string("tendon.finger_flexor_") + digit.digitName +
                        (leftSide ? ".left" : ".right"),
                    std::string("Flexor Tendon ") + digit.digitName + " " + sideTag,
                    "forearm_flexor_digitorum_superficialis", region, restWorld,
                    carpals, origin, distal, insertion, path,
                    thumb ? 0.0038f : 0.0030f, 0.25f, 1.1f, true);
        }
        // Extensor tendon: dorsal side, wrapping MCP/PIP/DIP.
        {
            const glm::vec3 origin = carpalWorld + glm::vec3(0.0f, 0.008f, dorsalZ);
            const glm::vec3 insertion = distalBase + glm::vec3(0.0f, -0.010f, dorsalZ);
            std::vector<glm::vec3> path = {origin,
                                           proximalBase + glm::vec3(0.0f, 0.02f, dorsalZ - 0.002f),
                                           proximalBase + glm::vec3(0.0f, -0.008f, dorsalZ)};
            if (!thumb) {
                path.push_back(middleBase + glm::vec3(0.0f, 0.0f, dorsalZ));
            }
            path.push_back(distalBase + glm::vec3(0.0f, 0.0f, dorsalZ));
            path.push_back(insertion);
            addOne(out, std::string("tendon.finger_extensor_") + digit.digitName +
                        (leftSide ? ".left" : ".right"),
                    std::string("Extensor Tendon ") + digit.digitName + " " + sideTag,
                    "forearm_extensor_digitorum", region, restWorld, carpals,
                    origin, distal, insertion, path,
                    thumb ? 0.0032f : 0.0025f, 0.18f, 1.0f, true);
        }
    }
}

void addBilateralTendonExplicit(
    std::vector<TendonDefinition>& out, const char* base, const char* display,
    const char* relatedMuscle, CharacterRegion regionLeft,
    const std::array<glm::mat4, kCharacterBoneCount>& restWorld,
    CharacterBoneId originBoneLeft, const glm::vec3& originWorld,
    CharacterBoneId insertionBoneLeft, const glm::vec3& insertionWorld,
    const std::vector<glm::vec3>& guides, float radius, float restTension,
    float stiffness, bool wrapsJoint, const char* passage,
    const char* geometryKind) {
    std::vector<glm::vec3> leftPath;
    leftPath.push_back(originWorld);
    for (const glm::vec3& g : guides) leftPath.push_back(g);
    leftPath.push_back(insertionWorld);
    const std::string leftId = std::string("tendon.") + base + ".left";
    const std::string rightId = std::string("tendon.") + base + ".right";
    addOne(out, leftId, std::string(display) + " Left", relatedMuscle,
           regionLeft, restWorld, originBoneLeft, originWorld,
           insertionBoneLeft, insertionWorld, leftPath, radius, restTension,
           stiffness, wrapsJoint);
    if (!out.empty()) {
        out.back().passage = passage;
        out.back().geometryKind = geometryKind;
        out.back().fiberOrientation =
            std::string(geometryKind) == "flattened_cord" ||
                    std::string(geometryKind) == "flat_tendon"
                ? "parallel longitudinal collagen bundles in a flattened cross-section"
                : "longitudinal collagen bundles following the centreline";
    }
    std::vector<glm::vec3> rightPath;
    rightPath.reserve(leftPath.size());
    for (const glm::vec3& p : leftPath) rightPath.push_back(mirrorPoint(p));
    addOne(out, rightId, std::string(display) + " Right", relatedMuscle,
           mirrorRegion(regionLeft), restWorld,
           mirrorBone(originBoneLeft), mirrorPoint(originWorld),
           mirrorBone(insertionBoneLeft), mirrorPoint(insertionWorld),
           rightPath, radius, restTension, stiffness, wrapsJoint);
    if (!out.empty()) {
        out.back().passage = passage;
        out.back().geometryKind = geometryKind;
        out.back().fiberOrientation =
            std::string(geometryKind) == "flattened_cord" ||
                    std::string(geometryKind) == "flat_tendon"
                ? "parallel longitudinal collagen bundles in a flattened cross-section"
                : "longitudinal collagen bundles following the centreline";
    }
}

bool upperLimbTendonRegion(CharacterRegion region) {
    switch (region) {
        case CharacterRegion::LeftUpperArm:
        case CharacterRegion::RightUpperArm:
        case CharacterRegion::LeftForearm:
        case CharacterRegion::RightForearm:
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
            return true;
        default:
            return false;
    }
}

void refineUpperLimbTendons(
    std::vector<TendonDefinition>& out,
    const std::array<glm::mat4, kCharacterBoneCount>& restWorld,
    const CharacterUpperLimbLandmarks::Layout& layout) {
    const auto sideFor = [&](const std::string& id)
        -> const CharacterUpperLimbLandmarks::Side& {
        const bool right = id.size() >= 7u &&
            id.compare(id.size() - 6u, 6u, ".right") == 0;
        return layout.sides[right ? 1u : 0u];
    };
    const auto setPath = [&](TendonDefinition& d, const glm::vec3& A,
                             const glm::vec3& B,
                             const std::vector<glm::vec3>& guides) {
        d.originLocal = glm::vec3(
            glm::inverse(restWorld[static_cast<size_t>(d.originBone)]) *
            glm::vec4(A, 1.0f));
        d.insertionLocal = glm::vec3(
            glm::inverse(restWorld[static_cast<size_t>(d.insertionBone)]) *
            glm::vec4(B, 1.0f));
        d.restPath.clear();
        d.restPath.push_back(A);
        for (const auto& g : guides) d.restPath.push_back(g);
        d.restPath.push_back(B);
    };
    const float base = layout.base;
    for (TendonDefinition& d : out) {
        if (!upperLimbTendonRegion(d.region)) continue;
        const std::string prefix = "tendon.";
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
        if (baseId == "biceps") {
            const glm::vec3 A = glm::mix(s.shaftMid, s.elbowCenter, 0.30f) +
                glm::vec3(0.0f, 0.0f, 0.010f * base);
            const glm::vec3 B = s.bicepsRadialTuberosity;
            setPath(d, A, B, {glm::mix(A, B, 0.55f) +
                              glm::vec3(0.0f, 0.0f, 0.006f * base)});
        } else if (baseId == "triceps") {
            const glm::vec3 A = glm::mix(s.shaftMid, s.elbowCenter, 0.35f) +
                glm::vec3(0.0f, 0.0f, -0.010f * base);
            const glm::vec3 B = s.tricepsOlecranonInsertion;
            setPath(d, A, B, {glm::mix(A, B, 0.55f) +
                              glm::vec3(0.0f, 0.0f, -0.006f * base)});
        } else if (baseId == "wrist_flexor_bundle") {
            const glm::vec3 A = s.carpalTunnelCenter +
                glm::vec3(0.0f, 0.010f * base, 0.004f * base);
            const glm::vec3 B = s.palmarAponeurosisDistal +
                glm::vec3(0.0f, 0.0f, 0.002f * base);
            setPath(d, A, B, {s.carpalTunnelCenter +
                              glm::vec3(0.0f, 0.0f, 0.004f * base),
                              glm::mix(s.carpalTunnelCenter,
                                       s.palmarAponeurosisProximal, 0.4f)});
        } else if (baseId == "wrist_extensor_bundle") {
            const glm::vec3 A = s.extensorRetinaculumRadial * 0.55f +
                s.extensorRetinaculumUlnar * 0.45f +
                glm::vec3(0.0f, 0.018f * base, 0.0f);
            const glm::vec3 B = s.dorsalHandCenter +
                glm::vec3(0.0f, 0.010f * base, -0.004f * base);
            setPath(d, A, B, {glm::mix(s.extensorRetinaculumRadial,
                                       s.extensorRetinaculumUlnar, 0.45f),
                              glm::mix(A, B, 0.6f) +
                                  glm::vec3(0.0f, 0.0f, -0.004f * base)});
        } else if (baseId == "common_flexor_tendon") {
            const glm::vec3 A = s.commonFlexorOrigin;
            const glm::vec3 B = glm::mix(s.commonFlexorOrigin,
                                         s.radialShaft[1], 0.35f) +
                glm::vec3(0.0f, 0.0f, 0.007f * base);
            setPath(d, A, B, {glm::mix(A, B, 0.5f)});
        } else if (baseId == "common_extensor_tendon") {
            const glm::vec3 A = s.commonExtensorOrigin;
            const glm::vec3 B = glm::mix(s.commonExtensorOrigin,
                                         s.ulnarShaft[1], 0.35f) +
                glm::vec3(0.0f, 0.0f, -0.007f * base);
            setPath(d, A, B, {glm::mix(A, B, 0.5f)});
        } else if (baseId == "brachioradialis_tendon") {
            const glm::vec3 A = s.brachioradialisOrigin;
            const glm::vec3 B = s.brachioradialisInsertion;
            setPath(d, A, B, {s.brachioradialisOrigin + glm::vec3(0.0f, -0.040f * base, 0.004f * base),
                              glm::mix(A, B, 0.55f) + glm::vec3(0.0f, 0.0f, 0.003f * base)});
        } else if (baseId == "flexor_carpi_radialis_tendon") {
            const glm::vec3 A = s.commonFlexorOrigin +
                glm::vec3(0.0f, -0.012f * base, 0.004f * base);
            const glm::vec3 B = s.flexorCarpiRadialisInsertion;
            setPath(d, A, B, {s.radialShaft[2] + glm::vec3(-sx * 0.004f * base, 0.0f, 0.008f * base),
                              s.carpalTunnelCenter + glm::vec3(sx * 0.005f * base, 0.0f, 0.004f * base)});
        } else if (baseId == "flexor_carpi_ulnaris_tendon") {
            const glm::vec3 A = s.flexorCarpiUlnarisOrigin;
            const glm::vec3 B = s.flexorCarpiUlnarisInsertion;
            setPath(d, A, B, {s.ulnarShaft[3] + glm::vec3(0.0f, 0.0f, 0.004f * base)});
        } else if (baseId == "palmaris_longus_tendon") {
            const glm::vec3 A = s.palmarisLongusOrigin;
            const glm::vec3 B = s.palmarisLongusInsertion;
            setPath(d, A, B, {glm::mix(A, B, 0.45f) + glm::vec3(0.0f, 0.0f, 0.006f * base),
                              s.carpalTunnelCenter + glm::vec3(0.0f, 0.0f, 0.006f * base)});
        } else if (baseId == "flexor_digitorum_superficialis_tendon") {
            const glm::vec3 A = s.commonFlexorOrigin + glm::vec3(0.0f, -0.008f * base, 0.0f);
            const glm::vec3 B = s.flexorDigitorumSuperficialisInsertion;
            setPath(d, A, B, {s.carpalTunnelCenter + glm::vec3(0.0f, 0.0f, 0.004f * base),
                              glm::mix(s.carpalTunnelCenter, B, 0.45f)});
        } else if (baseId == "flexor_digitorum_profundus_tendon") {
            const glm::vec3 A = s.flexorDigitorumProfundusOrigin;
            const glm::vec3 B = s.flexorDigitorumProfundusInsertion;
            setPath(d, A, B, {s.carpalTunnelCenter + glm::vec3(0.0f, 0.0f, 0.003f * base),
                              glm::mix(s.carpalTunnelCenter, B, 0.42f)});
        } else if (baseId == "flexor_pollicis_longus_tendon") {
            const glm::vec3 A = s.flexorPollicisLongusOrigin;
            const glm::vec3 B = s.flexorPollicisLongusInsertion;
            setPath(d, A, B, {s.carpalTunnelCenter + glm::vec3(-sx * 0.003f * base, 0.0f, 0.004f * base),
                              s.digits[0].proximalBaseCenter + glm::vec3(0.0f, 0.0f, 0.004f * base)});
        } else if (baseId == "extensor_carpi_radialis_longus_tendon") {
            const glm::vec3 A = s.extensorCarpiRadialisLongusOrigin;
            const glm::vec3 B = s.extensorCarpiRadialisLongusInsertion;
            setPath(d, A, B, {glm::mix(s.lateralEpicondyle, B, 0.45f) +
                              glm::vec3(sx * 0.004f * base, 0.0f, -0.006f * base)});
        } else if (baseId == "extensor_carpi_radialis_brevis_tendon") {
            const glm::vec3 A = s.extensorCarpiRadialisBrevisOrigin;
            const glm::vec3 B = s.extensorCarpiRadialisBrevisInsertion;
            setPath(d, A, B, {s.radialShaft[3] + glm::vec3(sx * 0.004f * base, 0.0f, -0.006f * base),
                              s.extensorRetinaculumRadial * 0.6f +
                                  s.extensorRetinaculumUlnar * 0.4f +
                                  glm::vec3(0.0f, 0.010f * base, 0.0f)});
        } else if (baseId == "forearm_extensor_digitorum") {
            const glm::vec3 A = s.extensorDigitorumOrigin;
            const glm::vec3 B = s.dorsalHandCenter +
                glm::vec3(0.0f, 0.006f * base, 0.0f);
            setPath(d, A, B, {s.carpalTunnelCenter * 0.4f +
                                  s.extensorRetinaculumRadial * 0.6f -
                                  glm::vec3(0.0f, 0.0f, 0.004f * base)});
        } else if (baseId == "extensor_carpi_ulnaris_tendon") {
            const glm::vec3 A = s.extensorCarpiUlnarisOrigin;
            const glm::vec3 B = s.extensorCarpiUlnarisInsertion;
            setPath(d, A, B, {s.ulnarShaft[3] + glm::vec3(0.0f, 0.0f, -0.006f * base),
                              s.extensorRetinaculumUlnar});
        } else if (baseId == "extensor_digiti_minimi_tendon") {
            const glm::vec3 A = s.extensorDigitiMinimiOrigin;
            const glm::vec3 B = s.extensorDigitiMinimiInsertion;
            setPath(d, A, B, {s.extensorRetinaculumUlnar + glm::vec3(0.0f, 0.0f, -0.002f * base)});
        } else if (baseId == "extensor_pollicis_longus_tendon") {
            const glm::vec3 A = s.extensorPollicisLongusOrigin;
            const glm::vec3 B = s.extensorPollicisLongusInsertion;
            setPath(d, A, B, {s.ulnarShaft[4] + glm::vec3(sx * 0.003f * base, 0.0f, -0.005f * base),
                              s.digits[0].proximalBaseCenter + glm::vec3(0.0f, 0.0f, -0.003f * base)});
        } else if (baseId == "extensor_pollicis_brevis_tendon") {
            const glm::vec3 A = s.extensorPollicisBrevisOrigin;
            const glm::vec3 B = s.extensorPollicisBrevisInsertion;
            setPath(d, A, B, {s.extensorRetinaculumRadial + glm::vec3(0.0f, 0.0f, -0.002f * base),
                              s.digits[0].metacarpalHeadCenter + glm::vec3(0.0f, 0.0f, -0.004f * base)});
        } else if (baseId == "extensor_indicis_tendon") {
            const glm::vec3 A = s.extensorIndicisOrigin;
            const glm::vec3 B = s.extensorIndicisInsertion;
            setPath(d, A, B, {s.dorsalHandCenter + glm::vec3(0.0f, 0.0f, -0.004f * base),
                              s.digits[1].proximalBaseCenter + glm::vec3(0.0f, 0.0f, -0.003f * base)});
        } else if (baseId == "abductor_pollicis_longus_tendon") {
            const glm::vec3 A = s.abductorPollicisLongusOrigin;
            const glm::vec3 B = s.abductorPollicisLongusInsertion;
            setPath(d, A, B, {s.radialShaft[3] + glm::vec3(sx * 0.005f * base, 0.0f, -0.004f * base),
                              s.extensorRetinaculumRadial + glm::vec3(0.0f, 0.0f, -0.002f * base)});
        } else if (baseId.rfind("finger_flexor_", 0) == 0 ||
                   baseId.rfind("finger_extensor_", 0) == 0) {
            const bool flexor = baseId.rfind("finger_flexor_", 0) == 0;
            const std::string digitName = baseId.substr(
                flexor ? std::string("finger_flexor_").size()
                       : std::string("finger_extensor_").size());
            int dIdx = -1;
            if (digitName == "thumb") dIdx = 0;
            else if (digitName == "index") dIdx = 1;
            else if (digitName == "middle") dIdx = 2;
            else if (digitName == "ring") dIdx = 3;
            else if (digitName == "little") dIdx = 4;
            if (dIdx < 0) continue;
            const auto& dig = s.digits[static_cast<size_t>(dIdx)];
            const float sideZ = flexor ? 1.0f : -1.0f;
            const glm::vec3 origin = s.carpalTunnelCenter +
                glm::vec3(0.0f, 0.012f * base,
                          (flexor ? 0.0045f : -0.0040f) * base);
            const glm::vec3 insertion = dig.distalBaseCenter +
                glm::vec3(0.0f, -0.004f * base,
                          sideZ * 0.0030f * base);
            std::vector<glm::vec3> guides;
            guides.push_back(dig.proximalBaseCenter +
                glm::vec3(0.0f, 0.005f * base,
                          sideZ * 0.0035f * base));
            if (!dig.thumb)
                guides.push_back(dig.middleBaseCenter +
                    glm::vec3(0.0f, 0.0f,
                              sideZ * 0.0030f * base));
            guides.push_back(dig.distalBaseCenter +
                glm::vec3(0.0f, 0.002f * base,
                          sideZ * 0.0025f * base));
            setPath(d, origin, insertion, guides);
        }
    }
}


void refineLowerLimbTendons(
    std::vector<TendonDefinition>& out,
    const std::array<glm::mat4, kCharacterBoneCount>& restWorld,
    const CharacterLowerLimbLandmarks::Layout& layout) {
    const auto sideFor = [&](const std::string& id)
        -> const CharacterLowerLimbLandmarks::Side& {
        const bool right = id.size() >= 7u &&
            id.compare(id.size() - 6u, 6u, ".right") == 0;
        return layout.sides[right ? 1u : 0u];
    };
    const auto setPath = [&](TendonDefinition& d, const glm::vec3& A,
                             const glm::vec3& B,
                             const std::vector<glm::vec3>& guides) {
        d.originLocal = glm::vec3(
            glm::inverse(restWorld[static_cast<size_t>(d.originBone)]) *
            glm::vec4(A, 1.0f));
        d.insertionLocal = glm::vec3(
            glm::inverse(restWorld[static_cast<size_t>(d.insertionBone)]) *
            glm::vec4(B, 1.0f));
        d.restPath.clear();
        d.restPath.push_back(A);
        for (const auto& g : guides) d.restPath.push_back(g);
        d.restPath.push_back(B);
    };
    const float b = layout.base;
    for (TendonDefinition& d : out) {
        const std::string prefix = "tendon.";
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
        if (baseId == "achilles") {
            const glm::vec3 A = glm::mix(s.tibialShaft[3], s.calcanealTuberosity, 0.22f) +
                glm::vec3(0.0f, 0.0f, -0.018f * b);
            const glm::vec3 B = s.calcanealTuberosity +
                glm::vec3(0.0f, 0.006f * b, 0.002f * b);
            setPath(d, A, B, {glm::mix(A, B, 0.45f) + glm::vec3(0.0f, 0.0f, -0.010f * b),
                              glm::mix(A, B, 0.78f) + glm::vec3(0.0f, 0.0f, -0.004f * b)});
        } else if (baseId == "patellar") {
            const glm::vec3 A = s.patellarLigamentOrigin;
            const glm::vec3 B = s.patellarLigamentInsertion;
            setPath(d, A, B,
                    {glm::mix(A, B, 0.33f) + glm::vec3(0.0f, 0.0f, 0.004f * b),
                     glm::mix(A, B, 0.67f) + glm::vec3(0.0f, 0.0f, 0.003f * b)});
        } else if (baseId == "quadriceps") {
            const glm::vec3 A = glm::mix(s.femoralShaft[3], s.quadricepsTendonPoint, 0.55f) +
                glm::vec3(0.0f, 0.0f, 0.012f * b);
            const glm::vec3 B = s.quadricepsTendonPoint;
            setPath(d, A, B, {glm::mix(A, B, 0.55f) + glm::vec3(0.0f, 0.0f, 0.010f * b)});
        } else if (baseId == "plantar_fascia_tendon") {
            const glm::vec3 A = s.plantarAponeurosisOrigin;
            const glm::vec3 B = s.plantarAponeurosisInsertion;
            setPath(d, A, B, {glm::mix(A, B, 0.35f) + glm::vec3(0.0f, -0.006f * b, 0.0f),
                              glm::mix(A, B, 0.72f) + glm::vec3(0.0f, -0.003f * b, 0.0f)});
        } else if (baseId == "iliopsoas_tendon") {
            const glm::vec3 A = s.iliopsoasOrigin;
            const glm::vec3 B = s.iliopsoasInsertion;
            setPath(d, A, B, {glm::mix(A, B, 0.5f) + glm::vec3(0.0f, 0.0f, 0.008f * b)});
        } else if (baseId == "gluteus_medius_tendon") {
            setPath(d, s.gluteusMediusOrigin + glm::vec3(0.0f, -0.020f * b, 0.0f),
                    s.gluteusMediusInsertion, {glm::mix(s.gluteusMediusOrigin, s.gluteusMediusInsertion, 0.55f)});
        } else if (baseId == "gluteus_minimus_tendon") {
            setPath(d, s.gluteusMinimusOrigin + glm::vec3(0.0f, -0.015f * b, 0.0f),
                    s.gluteusMinimusInsertion, {glm::mix(s.gluteusMinimusOrigin, s.gluteusMinimusInsertion, 0.55f)});
        } else if (baseId == "gluteus_maximus_tendon") {
            setPath(d, s.gluteusMaximusOrigin, s.gluteusMaximusInsertion,
                    {glm::mix(s.gluteusMaximusOrigin, s.gluteusMaximusInsertion, 0.55f)});
        } else if (baseId == "piriformis_tendon") {
            setPath(d, s.piriformisOrigin, s.piriformisInsertion,
                    {glm::mix(s.piriformisOrigin, s.piriformisInsertion, 0.55f)});
        } else if (baseId == "obturator_internus_tendon") {
            setPath(d, s.obturatorInternusOrigin, s.obturatorInternusInsertion,
                    {glm::mix(s.obturatorInternusOrigin, s.obturatorInternusInsertion, 0.55f)});
        } else if (baseId == "adductor_magnus_tendon") {
            setPath(d, s.adductorMagnusOrigin + glm::vec3(0.0f, 0.020f * b, 0.0f),
                    s.adductorMagnusInsertion, {glm::mix(s.adductorMagnusOrigin, s.adductorMagnusInsertion, 0.55f)});
        } else if (baseId == "rectus_femoris_tendon") {
            setPath(d, glm::mix(s.rectusFemorisOrigin, s.rectusFemorisInsertion, 0.72f),
                    s.rectusFemorisInsertion, {glm::mix(s.rectusFemorisOrigin, s.rectusFemorisInsertion, 0.86f)});
        } else if (baseId == "biceps_femoris_tendon") {
            setPath(d, glm::mix(s.bicepsFemorisLongOrigin, s.bicepsFemorisLongInsertion, 0.75f),
                    s.bicepsFemorisLongInsertion, {glm::mix(s.bicepsFemorisLongOrigin, s.bicepsFemorisLongInsertion, 0.88f) + glm::vec3(sx * 0.004f * b, 0.0f, 0.0f)});
        } else if (baseId == "semitendinosus_tendon") {
            setPath(d, glm::mix(s.semitendinosusOrigin, s.semitendinosusInsertion, 0.78f),
                    s.semitendinosusInsertion, {glm::mix(s.semitendinosusOrigin, s.semitendinosusInsertion, 0.90f)});
        } else if (baseId == "semimembranosus_tendon") {
            setPath(d, glm::mix(s.semimembranosusOrigin, s.semimembranosusInsertion, 0.78f),
                    s.semimembranosusInsertion, {glm::mix(s.semimembranosusOrigin, s.semimembranosusInsertion, 0.90f)});
        } else if (baseId == "pes_anserinus_tendon") {
            setPath(d, glm::mix(s.gracilisOrigin, s.gracilisInsertion, 0.80f),
                    s.gracilisInsertion, {s.sartoriusInsertion + glm::vec3(0.0f, 0.006f * b, 0.002f * b)});
        } else if (baseId == "plantaris_tendon") {
            const glm::vec3 A = s.plantarisOrigin;
            const glm::vec3 B = s.plantarisInsertion;
            setPath(d, A, B, {glm::mix(A, B, 0.45f) + glm::vec3(0.0f, 0.0f, -0.012f * b),
                              s.calcanealTuberosity + glm::vec3(0.0f, 0.006f * b, -0.004f * b)});
        } else if (baseId == "tibialis_anterior_tendon") {
            const glm::vec3 A = s.tibialisAnteriorOrigin;
            const glm::vec3 B = s.tibialisAnteriorInsertion;
            setPath(d, A, B, {glm::mix(A, B, 0.55f) + glm::vec3(0.0f, 0.0f, 0.008f * b),
                              s.medialMalleolus + glm::vec3(0.0f, -0.010f * b, 0.012f * b)});
        } else if (baseId == "tibialis_posterior_tendon") {
            const glm::vec3 A = s.tibialisPosteriorOrigin;
            const glm::vec3 B = s.tibialisPosteriorInsertion;
            setPath(d, A, B, {s.tibialShaft[3] + glm::vec3(-sx * 0.008f * b, 0.0f, -0.004f * b),
                              s.medialMalleolus + glm::vec3(-sx * 0.008f * b, -0.006f * b, -0.006f * b),
                              s.sustentaculumTali});
        } else if (baseId == "fibularis_longus_tendon") {
            const glm::vec3 A = s.fibularisLongusOrigin;
            const glm::vec3 B = s.fibularisLongusInsertion;
            setPath(d, A, B, {s.fibularShaft[3] + glm::vec3(sx * 0.006f * b, 0.0f, -0.004f * b),
                              s.lateralMalleolusTip + glm::vec3(0.0f, -0.008f * b, 0.004f * b),
                              s.cuboidPlantarRidge});
        } else if (baseId == "fibularis_brevis_tendon") {
            const glm::vec3 A = s.fibularisBrevisOrigin;
            const glm::vec3 B = s.fibularisBrevisInsertion;
            setPath(d, A, B, {s.fibularShaft[4] + glm::vec3(sx * 0.004f * b, 0.0f, 0.0f),
                              s.lateralMalleolusTip + glm::vec3(0.0f, -0.006f * b, 0.002f * b)});
        } else if (baseId == "flexor_hallucis_longus_tendon") {
            const glm::vec3 A = s.flexorHallucisLongusOrigin;
            const glm::vec3 B = s.flexorHallucisLongusInsertion;
            setPath(d, A, B, {s.fibularShaft[4] + glm::vec3(-sx * 0.008f * b, 0.0f, -0.008f * b),
                              s.medialMalleolus + glm::vec3(0.0f, -0.010f * b, -0.006f * b),
                              s.sustentaculumTali, s.halluxSesamoidMedial});
        } else if (baseId == "flexor_digitorum_longus_tendon") {
            const glm::vec3 A = s.flexorDigitorumLongusOrigin;
            const glm::vec3 B = s.flexorDigitorumLongusInsertion;
            setPath(d, A, B, {s.tibialShaft[3] + glm::vec3(-sx * 0.006f * b, 0.0f, -0.006f * b),
                              s.medialMalleolus + glm::vec3(0.0f, -0.008f * b, -0.002f * b),
                              s.plantarAponeurosisInsertion});
        } else if (baseId == "extensor_hallucis_longus_tendon") {
            const glm::vec3 A = s.extensorHallucisLongusOrigin;
            const glm::vec3 B = s.extensorHallucisLongusInsertion;
            setPath(d, A, B, {glm::mix(A, B, 0.55f) + glm::vec3(0.0f, 0.0f, 0.006f * b),
                              s.medialMalleolus + glm::vec3(0.0f, -0.004f * b, 0.020f * b)});
        } else if (baseId == "extensor_digitorum_longus_tendon") {
            const glm::vec3 A = s.extensorDigitorumLongusOrigin;
            const glm::vec3 B = s.extensorDigitorumLongusInsertion;
            setPath(d, A, B, {glm::mix(A, B, 0.55f) + glm::vec3(0.0f, 0.0f, 0.006f * b),
                              s.dorsalFootCenter + glm::vec3(0.0f, 0.006f * b, 0.0f)});
        } else if (baseId == "extensor_digitorum_brevis_tendon") {
            const glm::vec3 A = s.extensorDigitorumBrevisOrigin;
            const glm::vec3 B = s.extensorDigitorumBrevisInsertion;
            setPath(d, A, B, {glm::mix(A, B, 0.5f) + glm::vec3(0.0f, 0.004f * b, 0.0f)});
        }
    }
}

}  // namespace

std::vector<TendonDefinition> TendonCatalogue::createDefaultHuman() {
    CharacterSkeleton skeleton;
    const auto restWorld = skeleton.restWorld();
    std::vector<TendonDefinition> out;
    out.reserve(64);

    addBilateral(out, "achilles", "Achilles Tendon", "gastrocnemius_medialis",
                 CharacterRegion::LeftLowerLeg, restWorld,
                 CharacterBoneId::LeftTibia, {0.09f, 0.31f, -0.048f},
                 CharacterBoneId::LeftTarsals, {0.09f, 0.045f, -0.058f},
                 {0.0f, 0.0f, -0.022f}, 0.0085f, 0.55f, 1.6f, true);
    addBilateral(out, "biceps", "Biceps Brachii Tendon", "biceps_brachii",
                 CharacterRegion::LeftUpperArm, restWorld,
                 CharacterBoneId::LeftHumerus, {0.212f, 1.245f, 0.022f},
                 CharacterBoneId::LeftRadius, {0.222f, 1.19f, 0.018f},
                 {0.012f, 0.0f, 0.01f}, 0.0060f, 0.35f, 1.25f, true);
    addBilateral(out, "triceps", "Triceps Tendon", "triceps_long_head",
                 CharacterRegion::LeftUpperArm, restWorld,
                 CharacterBoneId::LeftHumerus, {0.21f, 1.26f, -0.03f},
                 CharacterBoneId::LeftUlna, {0.20f, 1.19f, -0.028f},
                 {0.0f, 0.0f, -0.018f}, 0.0055f, 0.30f, 1.2f, true);
    addBilateral(out, "patellar", "Patellar Tendon", "rectus_femoris",
                 CharacterRegion::LeftLowerLeg, restWorld,
                 CharacterBoneId::LeftPatella, {0.09f, 0.498f, 0.058f},
                 CharacterBoneId::LeftTibia, {0.09f, 0.435f, 0.045f},
                 {0.0f, 0.0f, 0.012f}, 0.0090f, 0.50f, 1.5f, true);
    addBilateral(out, "quadriceps", "Quadriceps Tendon", "rectus_femoris",
                 CharacterRegion::LeftThigh, restWorld,
                 CharacterBoneId::LeftFemur, {0.09f, 0.60f, 0.03f},
                 CharacterBoneId::LeftPatella, {0.09f, 0.515f, 0.055f},
                 {0.0f, 0.0f, 0.022f}, 0.0095f, 0.40f, 1.4f, true);
    addBilateral(out, "wrist_flexor_bundle", "Wrist Flexor Tendon Bundle",
                 "forearm_flexor_digitorum_superficialis",
                 CharacterRegion::LeftForearm, restWorld,
                 CharacterBoneId::LeftUlna, {0.19f, 1.04f, 0.014f},
                 CharacterBoneId::LeftMetacarpal3, {0.212f, 0.94f, 0.006f},
                 {0.0f, 0.0f, 0.02f}, 0.0050f, 0.25f, 1.15f, true);
    addBilateral(out, "wrist_extensor_bundle", "Wrist Extensor Tendon Bundle",
                 "forearm_extensor_digitorum",
                 CharacterRegion::LeftForearm, restWorld,
                 CharacterBoneId::LeftRadius, {0.228f, 1.04f, -0.016f},
                 CharacterBoneId::LeftCarpals, {0.205f, 0.945f, -0.014f},
                 {0.0f, 0.0f, -0.02f}, 0.0045f, 0.20f, 1.1f, true);
    addBilateral(out, "supraspinatus", "Supraspinatus Tendon",
                 "supraspinatus", CharacterRegion::LeftUpperArm, restWorld,
                 CharacterBoneId::LeftScapula, {0.14f, 1.50f, -0.02f},
                 CharacterBoneId::LeftHumerus, {0.218f, 1.47f, 0.0f},
                 {0.0f, 0.015f, 0.0f}, 0.0055f, 0.30f, 1.3f, true);
    addBilateral(out, "infraspinatus", "Infraspinatus Tendon",
                 "infraspinatus", CharacterRegion::LeftUpperArm, restWorld,
                 CharacterBoneId::LeftScapula, {0.15f, 1.44f, -0.075f},
                 CharacterBoneId::LeftHumerus, {0.215f, 1.46f, -0.015f},
                 {0.0f, 0.0f, -0.02f}, 0.0055f, 0.25f, 1.25f, true);
    addBilateral(out, "subscapularis", "Subscapularis Tendon",
                 "subscapularis", CharacterRegion::LeftUpperArm, restWorld,
                 CharacterBoneId::LeftScapula, {0.13f, 1.43f, 0.012f},
                 CharacterBoneId::LeftHumerus, {0.20f, 1.465f, 0.022f},
                 {0.0f, 0.0f, 0.018f}, 0.0060f, 0.28f, 1.3f, true);
    addBilateral(out, "teres_minor", "Teres Minor Tendon", "teres_minor",
                 CharacterRegion::LeftUpperArm, restWorld,
                 CharacterBoneId::LeftScapula, {0.17f, 1.41f, -0.065f},
                 CharacterBoneId::LeftHumerus, {0.218f, 1.45f, -0.02f},
                 {0.0f, 0.0f, -0.015f}, 0.0045f, 0.22f, 1.2f, true);
    addBilateral(out, "biceps_long_head", "Biceps Long Head Tendon",
                 "biceps_brachii", CharacterRegion::LeftUpperArm, restWorld,
                 CharacterBoneId::LeftScapula, {0.16f, 1.485f, 0.0f},
                 CharacterBoneId::LeftHumerus, {0.185f, 1.40f, 0.02f},
                 {0.0f, 0.02f, 0.035f}, 0.0040f, 0.30f, 1.2f, true);
    addBilateral(out, "plantar_fascia_tendon", "Plantar Aponeurosis Band",
                 "plantar_fascia", CharacterRegion::LeftFoot, restWorld,
                 CharacterBoneId::LeftTarsals, {0.09f, 0.038f, -0.052f},
                 CharacterBoneId::LeftMetatarsal3, {0.096f, 0.026f, 0.05f},
                 {0.0f, -0.022f, 0.0f}, 0.0060f, 0.55f, 1.5f, false);


    // ── Task 12 comprehensive tendon additions ──────────────────────
    addBilateralTendonExplicit(out, "temporalis_tendon", "Temporalis Tendon", "temporalis",
        CharacterRegion::Face, restWorld,
        CharacterBoneId::Skull, {0.0550f, 1.7400f, 0.0300f},
        CharacterBoneId::Mandible, {0.0400f, 1.6900f, 0.0200f},
        {{0.0500f, 1.7200f, 0.0260f}}, 0.0045f, 0.35f, 1.25f, true,
        "temporal fossa", "flattened_cord");
    addBilateralTendonExplicit(out, "masseteric_tendon", "Masseteric Tendon", "masseter",
        CharacterRegion::Face, restWorld,
        CharacterBoneId::LeftZygomatic, {0.0600f, 1.7400f, 0.0350f},
        CharacterBoneId::Mandible, {0.0480f, 1.6850f, 0.0220f},
        {{0.0550f, 1.7100f, 0.0300f}}, 0.0050f, 0.35f, 1.25f, true,
        "masseteric space", "flattened_cord");
    addBilateralTendonExplicit(out, "sternocleidomastoid_sternal_tendon", "SCM Sternal Tendon", "sternocleidomastoid",
        CharacterRegion::Neck, restWorld,
        CharacterBoneId::Sternum, {0.0250f, 1.4700f, 0.0720f},
        CharacterBoneId::Skull, {0.0550f, 1.6600f, 0.0050f},
        {{0.0400f, 1.5600f, 0.0350f}}, 0.0050f, 0.32f, 1.20f, true,
        "carotid triangle", "cord");
    addBilateralTendonExplicit(out, "sternocleidomastoid_clavicular_tendon", "SCM Clavicular Tendon", "sternocleidomastoid",
        CharacterRegion::Neck, restWorld,
        CharacterBoneId::LeftClavicle, {0.0600f, 1.5000f, 0.0400f},
        CharacterBoneId::Skull, {0.0620f, 1.6600f, 0.0050f},
        {{0.0610f, 1.5800f, 0.0220f}}, 0.0042f, 0.30f, 1.15f, true,
        "carotid triangle", "cord");
    addBilateralTendonExplicit(out, "digastric_tendon", "Digastric Intermediate Tendon", "digastricus",
        CharacterRegion::Neck, restWorld,
        CharacterBoneId::Hyoid, {0.0180f, 1.5850f, 0.0350f},
        CharacterBoneId::Mandible, {0.0300f, 1.6150f, 0.0550f},
        {{0.0240f, 1.6000f, 0.0450f}}, 0.0028f, 0.22f, 1.05f, true,
        "submandibular triangle", "cord");
    addBilateralTendonExplicit(out, "scalenus_anterior_tendon", "Scalenus Anterior Tendon", "scalenus_anterior",
        CharacterRegion::Neck, restWorld,
        CharacterBoneId::LeftRib1, {0.0550f, 1.4700f, 0.0200f},
        CharacterBoneId::Cervical3, {0.0180f, 1.5550f, -0.0100f},
        {{0.0400f, 1.5200f, 0.0050f}}, 0.0035f, 0.25f, 1.10f, true,
        "interscalene triangle", "cord");
    addBilateralTendonExplicit(out, "levator_scapulae_tendon", "Levator Scapulae Tendon", "levator_scapulae",
        CharacterRegion::Neck, restWorld,
        CharacterBoneId::LeftScapula, {0.1150f, 1.4700f, -0.0750f},
        CharacterBoneId::Cervical2, {0.0220f, 1.5600f, -0.0400f},
        {{0.0750f, 1.5200f, -0.0600f}}, 0.0045f, 0.28f, 1.10f, true,
        "posterior triangle", "flattened_cord");
    addBilateralTendonExplicit(out, "longus_colli_tendon", "Longus Colli Tendon", "longus_colli",
        CharacterRegion::Neck, restWorld,
        CharacterBoneId::Thoracic2, {0.0220f, 1.3700f, -0.0350f},
        CharacterBoneId::Cervical5, {0.0180f, 1.4900f, -0.0100f},
        {{0.0200f, 1.4300f, -0.0250f}}, 0.0030f, 0.22f, 1.05f, true,
        "prevertebral space", "cord");
    addBilateralTendonExplicit(out, "biceps_short_head", "Biceps Short Head Tendon", "biceps_short_head",
        CharacterRegion::LeftUpperArm, restWorld,
        CharacterBoneId::LeftScapula, {0.1660f, 1.4860f, 0.0260f},
        CharacterBoneId::LeftHumerus, {0.2030f, 1.3900f, 0.0380f},
        {{0.1900f, 1.4450f, 0.0340f}}, 0.0045f, 0.30f, 1.25f, true,
        "bicipital groove", "cord");
    addBilateralTendonExplicit(out, "common_flexor_tendon", "Common Flexor Tendon", "forearm_flexor_carpi_radialis",
        CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftUlna, {0.1900f, 1.1700f, 0.0120f},
        CharacterBoneId::LeftHumerus, {0.1850f, 1.1980f, 0.0100f},
        {{0.1880f, 1.1850f, 0.0110f}}, 0.0060f, 0.32f, 1.30f, true,
        "cubital fossa", "flattened_cord");
    addBilateralTendonExplicit(out, "common_extensor_tendon", "Common Extensor Tendon", "forearm_extensor_digitorum",
        CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftRadius, {0.2350f, 1.1700f, -0.0120f},
        CharacterBoneId::LeftHumerus, {0.2350f, 1.2050f, -0.0120f},
        {{0.2360f, 1.1880f, -0.0120f}}, 0.0055f, 0.30f, 1.28f, true,
        "lateral epicondyle", "flattened_cord");
    addBilateralTendonExplicit(out, "brachioradialis_tendon", "Brachioradialis Tendon", "brachioradialis",
        CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftRadius, {0.2280f, 0.9800f, 0.0100f},
        CharacterBoneId::LeftHumerus, {0.2380f, 1.2500f, 0.0150f},
        {{0.2400f, 1.1300f, 0.0200f}, {0.2320f, 1.0400f, 0.0140f}}, 0.0038f, 0.26f, 1.15f, true,
        "radial tunnel", "flattened_cord");
    addBilateralTendonExplicit(out, "flexor_carpi_radialis_tendon", "Flexor Carpi Radialis Tendon", "forearm_flexor_carpi_radialis",
        CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftMetacarpal2, {0.2290f, 0.9400f, 0.0080f},
        CharacterBoneId::LeftHumerus, {0.1880f, 1.1900f, 0.0120f},
        {{0.2080f, 1.0400f, 0.0180f}, {0.2220f, 0.9750f, 0.0120f}}, 0.0035f, 0.25f, 1.15f, true,
        "carpal tunnel", "flattened_cord");
    addBilateralTendonExplicit(out, "flexor_carpi_ulnaris_tendon", "Flexor Carpi Ulnaris Tendon", "forearm_flexor_carpi_ulnaris",
        CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftCarpals, {0.1950f, 0.9450f, -0.0060f},
        CharacterBoneId::LeftHumerus, {0.1880f, 1.1900f, -0.0100f},
        {{0.1940f, 1.0300f, -0.0060f}, {0.1920f, 0.9750f, -0.0040f}}, 0.0035f, 0.25f, 1.15f, true,
        "cubital tunnel", "flattened_cord");
    addBilateralTendonExplicit(out, "palmaris_longus_tendon", "Palmaris Longus Tendon", "palmaris_longus",
        CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftCarpals, {0.2050f, 0.9500f, 0.0140f},
        CharacterBoneId::LeftHumerus, {0.1900f, 1.1900f, 0.0140f},
        {{0.2020f, 1.0500f, 0.0220f}, {0.2050f, 0.9800f, 0.0180f}}, 0.0028f, 0.22f, 1.10f, true,
        "carpal tunnel", "cord");
    addBilateralTendonExplicit(out, "flexor_digitorum_superficialis_tendon", "Flexor Digitorum Superficialis Tendon", "forearm_flexor_digitorum_superficialis",
        CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftCarpals, {0.2050f, 0.9500f, 0.0040f},
        CharacterBoneId::LeftHumerus, {0.1900f, 1.1850f, 0.0000f},
        {{0.2040f, 1.0500f, 0.0160f}, {0.2080f, 0.9780f, 0.0080f}}, 0.0045f, 0.26f, 1.18f, true,
        "carpal tunnel", "flattened_cord");
    addBilateralTendonExplicit(out, "flexor_digitorum_profundus_tendon", "Flexor Digitorum Profundus Tendon", "forearm_flexor_digitorum_profundus",
        CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftCarpals, {0.2050f, 0.9520f, 0.0080f},
        CharacterBoneId::LeftUlna, {0.1950f, 1.1800f, 0.0020f},
        {{0.2060f, 1.0500f, 0.0140f}, {0.2100f, 0.9780f, 0.0100f}}, 0.0045f, 0.26f, 1.20f, true,
        "carpal tunnel", "flattened_cord");
    addBilateralTendonExplicit(out, "flexor_pollicis_longus_tendon", "Flexor Pollicis Longus Tendon", "forearm_flexor_pollicis_longus",
        CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftThumbDistal, {0.2530f, 0.8770f, 0.0260f},
        CharacterBoneId::LeftRadius, {0.2140f, 1.1750f, 0.0060f},
        {{0.2320f, 1.0200f, 0.0220f}, {0.2460f, 0.9350f, 0.0240f}}, 0.0032f, 0.28f, 1.30f, true,
        "carpal tunnel", "cord");
    addBilateralTendonExplicit(out, "extensor_carpi_radialis_longus_tendon", "Extensor Carpi Radialis Longus Tendon", "forearm_extensor_carpi_radialis_longus",
        CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftMetacarpal2, {0.2290f, 0.9400f, 0.0040f},
        CharacterBoneId::LeftHumerus, {0.2260f, 1.2620f, -0.0100f},
        {{0.2320f, 1.0400f, -0.0180f}, {0.2300f, 0.9750f, -0.0080f}}, 0.0038f, 0.24f, 1.12f, true,
        "wrist extensor compartment", "flattened_cord");
    addBilateralTendonExplicit(out, "extensor_carpi_radialis_brevis_tendon", "Extensor Carpi Radialis Brevis Tendon", "forearm_extensor_carpi_radialis_brevis",
        CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftMetacarpal3, {0.2120f, 0.9400f, 0.0040f},
        CharacterBoneId::LeftHumerus, {0.2280f, 1.2320f, -0.0120f},
        {{0.2200f, 1.0400f, -0.0180f}, {0.2160f, 0.9750f, -0.0060f}}, 0.0035f, 0.24f, 1.12f, true,
        "wrist extensor compartment", "flattened_cord");
    addBilateralTendonExplicit(out, "forearm_extensor_digitorum", "Extensor Digitorum Tendon", "forearm_extensor_digitorum",
        CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftCarpals, {0.2050f, 0.9550f, -0.0140f},
        CharacterBoneId::LeftHumerus, {0.2280f, 1.1900f, -0.0160f},
        {{0.2180f, 1.0400f, -0.0280f}, {0.2080f, 0.9750f, -0.0200f}}, 0.0050f, 0.22f, 1.12f, true,
        "wrist extensor compartment", "flattened_cord");
    addBilateralTendonExplicit(out, "extensor_carpi_ulnaris_tendon", "Extensor Carpi Ulnaris Tendon", "forearm_extensor_carpi_ulnaris",
        CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftMetacarpal5, {0.1780f, 0.9420f, 0.0000f},
        CharacterBoneId::LeftHumerus, {0.2150f, 1.1900f, -0.0220f},
        {{0.1900f, 1.0400f, -0.0180f}, {0.1800f, 0.9750f, -0.0080f}}, 0.0036f, 0.22f, 1.12f, true,
        "wrist extensor compartment", "flattened_cord");
    addBilateralTendonExplicit(out, "extensor_digiti_minimi_tendon", "Extensor Digiti Minimi Tendon", "forearm_extensor_digiti_minimi",
        CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftMetacarpal5, {0.1780f, 0.9420f, 0.0000f},
        CharacterBoneId::LeftHumerus, {0.2250f, 1.2220f, -0.0180f},
        {{0.1940f, 1.0500f, -0.0260f}, {0.1800f, 0.9800f, -0.0120f}}, 0.0028f, 0.20f, 1.08f, true,
        "wrist extensor compartment", "cord");
    addBilateralTendonExplicit(out, "extensor_pollicis_longus_tendon", "Extensor Pollicis Longus Tendon", "forearm_extensor_pollicis_longus",
        CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftThumbDistal, {0.2530f, 0.8770f, 0.0260f},
        CharacterBoneId::LeftUlna, {0.2030f, 1.1500f, -0.0180f},
        {{0.2240f, 1.0100f, -0.0120f}, {0.2460f, 0.9300f, 0.0040f}}, 0.0032f, 0.24f, 1.18f, true,
        "wrist extensor compartment", "cord");
    addBilateralTendonExplicit(out, "extensor_pollicis_brevis_tendon", "Extensor Pollicis Brevis Tendon", "forearm_extensor_pollicis_brevis",
        CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftThumbProximal, {0.2460f, 0.9050f, 0.0220f},
        CharacterBoneId::LeftRadius, {0.2220f, 1.1600f, -0.0160f},
        {{0.2360f, 1.0200f, -0.0060f}, {0.2440f, 0.9350f, 0.0140f}}, 0.0030f, 0.22f, 1.15f, true,
        "wrist extensor compartment", "cord");
    addBilateralTendonExplicit(out, "extensor_indicis_tendon", "Extensor Indicis Tendon", "extensor_indicis",
        CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftIndexMiddle, {0.2290f, 0.9000f, 0.0060f},
        CharacterBoneId::LeftUlna, {0.2020f, 1.1000f, -0.0200f},
        {{0.2080f, 1.0300f, -0.0160f}, {0.2240f, 0.9520f, -0.0020f}}, 0.0028f, 0.20f, 1.10f, true,
        "wrist extensor compartment", "cord");
    addBilateralTendonExplicit(out, "abductor_pollicis_longus_tendon", "Abductor Pollicis Longus Tendon", "abductor_pollicis_longus",
        CharacterRegion::LeftForearm, restWorld,
        CharacterBoneId::LeftMetacarpal1, {0.2350f, 0.9450f, 0.0160f},
        CharacterBoneId::LeftRadius, {0.2050f, 1.1400f, -0.0200f},
        {{0.2200f, 1.0600f, -0.0100f}, {0.2330f, 0.9800f, 0.0060f}}, 0.0032f, 0.22f, 1.12f, true,
        "radial wrist compartment", "flattened_cord");
    addBilateralTendonExplicit(out, "rectus_tendinous_intersection_superior", "Rectus Tendinous Intersection Superior", "rectus_abdominis",
        CharacterRegion::Abdomen, restWorld,
        CharacterBoneId::Pelvis, {0.0200f, 1.2900f, 0.0900f},
        CharacterBoneId::LeftRibsLower, {0.0750f, 1.3000f, 0.0840f},
        {{0.0480f, 1.2960f, 0.0880f}}, 0.0030f, 0.30f, 1.20f, false,
        "rectus sheath", "flat_tendon");
    addBilateralTendonExplicit(out, "rectus_tendinous_intersection_middle", "Rectus Tendinous Intersection Middle", "rectus_abdominis",
        CharacterRegion::Abdomen, restWorld,
        CharacterBoneId::Pelvis, {0.0200f, 1.1700f, 0.0890f},
        CharacterBoneId::LeftRibsLower, {0.0750f, 1.1800f, 0.0840f},
        {{0.0480f, 1.1760f, 0.0870f}}, 0.0030f, 0.30f, 1.20f, false,
        "rectus sheath", "flat_tendon");
    addBilateralTendonExplicit(out, "rectus_tendinous_intersection_inferior", "Rectus Tendinous Intersection Inferior", "rectus_abdominis",
        CharacterRegion::Abdomen, restWorld,
        CharacterBoneId::Pelvis, {0.0200f, 1.0500f, 0.0840f},
        CharacterBoneId::LeftRibsLower, {0.0750f, 1.0600f, 0.0800f},
        {{0.0480f, 1.0560f, 0.0820f}}, 0.0030f, 0.30f, 1.20f, false,
        "rectus sheath", "flat_tendon");
    addBilateralTendonExplicit(out, "iliopsoas_tendon", "Iliopsoas Tendon", "iliopsoas",
        CharacterRegion::LeftThigh, restWorld,
        CharacterBoneId::Lumbar3, {0.0280f, 1.2080f, 0.0000f},
        CharacterBoneId::LeftFemur, {0.0940f, 0.9000f, 0.0100f},
        {{0.0500f, 1.1000f, 0.0200f}, {0.0780f, 0.9600f, 0.0160f}}, 0.0065f, 0.35f, 1.30f, true,
        "femoral triangle", "flattened_cord");
    addBilateralTendonExplicit(out, "gluteus_medius_tendon", "Gluteus Medius Tendon", "gluteus_medius",
        CharacterRegion::Pelvis, restWorld,
        CharacterBoneId::LeftIlium, {0.1150f, 1.0000f, -0.0320f},
        CharacterBoneId::LeftFemur, {0.1180f, 0.9200f, -0.0120f},
        {{0.1180f, 0.9550f, -0.0200f}}, 0.0065f, 0.34f, 1.30f, true,
        "peritrochanteric space", "flattened_cord");
    addBilateralTendonExplicit(out, "gluteus_minimus_tendon", "Gluteus Minimus Tendon", "gluteus_minimus",
        CharacterRegion::Pelvis, restWorld,
        CharacterBoneId::LeftIlium, {0.0920f, 0.9900f, -0.0200f},
        CharacterBoneId::LeftFemur, {0.1070f, 0.9300f, 0.0000f},
        {{0.1000f, 0.9550f, -0.0080f}}, 0.0058f, 0.32f, 1.28f, true,
        "peritrochanteric space", "flattened_cord");
    addBilateralTendonExplicit(out, "gluteus_maximus_tendon", "Gluteus Maximus Tendon", "gluteus_maximus",
        CharacterRegion::Pelvis, restWorld,
        CharacterBoneId::Sacrum, {0.0720f, 0.9400f, -0.0820f},
        CharacterBoneId::LeftFemur, {0.1080f, 0.8650f, -0.0300f},
        {{0.0950f, 0.9000f, -0.0550f}}, 0.0080f, 0.36f, 1.32f, true,
        "deep gluteal space", "flattened_cord");
    addBilateralTendonExplicit(out, "piriformis_tendon", "Piriformis Tendon", "piriformis",
        CharacterRegion::Pelvis, restWorld,
        CharacterBoneId::Sacrum, {0.0450f, 0.9450f, -0.0700f},
        CharacterBoneId::LeftFemur, {0.1280f, 0.9250f, -0.0120f},
        {{0.0950f, 0.9360f, -0.0400f}}, 0.0045f, 0.28f, 1.18f, true,
        "greater sciatic foramen", "cord");
    addBilateralTendonExplicit(out, "obturator_internus_tendon", "Obturator Internus Tendon", "obturator_internus",
        CharacterRegion::Pelvis, restWorld,
        CharacterBoneId::LeftIschium, {0.0450f, 0.9000f, -0.0300f},
        CharacterBoneId::LeftFemur, {0.1260f, 0.9250f, -0.0150f},
        {{0.0880f, 0.9160f, -0.0360f}, {0.1120f, 0.9220f, -0.0220f}}, 0.0045f, 0.28f, 1.18f, true,
        "lesser sciatic foramen", "cord");
    addBilateralTendonExplicit(out, "adductor_magnus_tendon", "Adductor Magnus Tendon", "adductor_magnus",
        CharacterRegion::LeftThigh, restWorld,
        CharacterBoneId::LeftIschium, {0.0450f, 0.9200f, -0.0300f},
        CharacterBoneId::LeftFemur, {0.0760f, 0.6000f, -0.0100f},
        {{0.0620f, 0.8200f, -0.0260f}, {0.0720f, 0.7000f, -0.0180f}}, 0.0060f, 0.30f, 1.25f, true,
        "adductor canal", "flattened_cord");
    addBilateralTendonExplicit(out, "rectus_femoris_tendon", "Rectus Femoris Tendon", "rectus_femoris",
        CharacterRegion::LeftThigh, restWorld,
        CharacterBoneId::Pelvis, {0.0750f, 0.9750f, 0.0380f},
        CharacterBoneId::LeftPatella, {0.0900f, 0.5100f, 0.0500f},
        {{0.0860f, 0.8000f, 0.0640f}, {0.0900f, 0.6000f, 0.0540f}}, 0.0070f, 0.36f, 1.35f, true,
        "anterior thigh compartment", "flattened_cord");
    addBilateralTendonExplicit(out, "biceps_femoris_tendon", "Biceps Femoris Tendon", "biceps_femoris_long_head",
        CharacterRegion::LeftThigh, restWorld,
        CharacterBoneId::LeftIschium, {0.0500f, 0.9250f, -0.0550f},
        CharacterBoneId::LeftFibula, {0.1100f, 0.4800f, -0.0060f},
        {{0.1000f, 0.7600f, -0.0780f}, {0.1180f, 0.5800f, -0.0400f}}, 0.0065f, 0.34f, 1.32f, true,
        "popliteal fossa", "cord");
    addBilateralTendonExplicit(out, "semitendinosus_tendon", "Semitendinosus Tendon", "semitendinosus",
        CharacterRegion::LeftThigh, restWorld,
        CharacterBoneId::LeftIschium, {0.0500f, 0.9200f, -0.0550f},
        CharacterBoneId::LeftTibia, {0.0700f, 0.4820f, 0.0120f},
        {{0.0700f, 0.7600f, -0.0880f}, {0.0720f, 0.5800f, -0.0500f}}, 0.0058f, 0.32f, 1.28f, true,
        "popliteal fossa", "cord");
    addBilateralTendonExplicit(out, "semimembranosus_tendon", "Semimembranosus Tendon", "semimembranosus",
        CharacterRegion::LeftThigh, restWorld,
        CharacterBoneId::LeftIschium, {0.0600f, 0.9200f, -0.0600f},
        CharacterBoneId::LeftTibia, {0.0780f, 0.4920f, -0.0200f},
        {{0.0840f, 0.7600f, -0.0860f}, {0.0820f, 0.5800f, -0.0520f}}, 0.0060f, 0.32f, 1.28f, true,
        "popliteal fossa", "flattened_cord");
    addBilateralTendonExplicit(out, "pes_anserinus_tendon", "Pes Anserinus Tendon", "sartorius",
        CharacterRegion::LeftLowerLeg, restWorld,
        CharacterBoneId::LeftTibia, {0.0620f, 0.4820f, 0.0120f},
        CharacterBoneId::LeftTibia, {0.0700f, 0.4450f, 0.0350f},
        {{0.0660f, 0.4650f, 0.0250f}}, 0.0058f, 0.30f, 1.25f, true,
        "pes anserinus", "flattened_cord");
    addBilateralTendonExplicit(out, "plantaris_tendon", "Plantaris Tendon", "plantaris",
        CharacterRegion::LeftLowerLeg, restWorld,
        CharacterBoneId::LeftFemur, {0.1000f, 0.5050f, -0.0300f},
        CharacterBoneId::LeftTarsals, {0.0900f, 0.0560f, -0.0560f},
        {{0.0950f, 0.3600f, -0.0620f}, {0.0920f, 0.1800f, -0.0600f}}, 0.0028f, 0.22f, 1.12f, true,
        "popliteal fossa", "cord");
    addBilateralTendonExplicit(out, "tibialis_anterior_tendon", "Tibialis Anterior Tendon", "tibialis_anterior",
        CharacterRegion::LeftLowerLeg, restWorld,
        CharacterBoneId::LeftMetatarsal1, {0.0760f, 0.0460f, 0.0180f},
        CharacterBoneId::LeftTibia, {0.1020f, 0.4500f, 0.0220f},
        {{0.0880f, 0.2200f, 0.0240f}, {0.0780f, 0.1000f, 0.0200f}}, 0.0048f, 0.30f, 1.25f, true,
        "anterior tarsal tunnel", "flattened_cord");
    addBilateralTendonExplicit(out, "tibialis_posterior_tendon", "Tibialis Posterior Tendon", "tibialis_posterior",
        CharacterRegion::LeftLowerLeg, restWorld,
        CharacterBoneId::LeftTarsals, {0.0860f, 0.0620f, -0.0120f},
        CharacterBoneId::LeftTibia, {0.0960f, 0.4400f, -0.0260f},
        {{0.0860f, 0.2500f, -0.0360f}, {0.0800f, 0.1200f, -0.0260f}}, 0.0045f, 0.30f, 1.28f, true,
        "tarsal tunnel", "cord");
    addBilateralTendonExplicit(out, "fibularis_longus_tendon", "Fibularis Longus Tendon", "peroneus_longus",
        CharacterRegion::LeftLowerLeg, restWorld,
        CharacterBoneId::LeftMetatarsal1, {0.0720f, 0.0460f, 0.0140f},
        CharacterBoneId::LeftFibula, {0.1220f, 0.4500f, -0.0040f},
        {{0.1260f, 0.2400f, 0.0000f}, {0.1020f, 0.0750f, 0.0060f}}, 0.0040f, 0.28f, 1.20f, true,
        "lateral ankle compartment", "cord");
    addBilateralTendonExplicit(out, "fibularis_brevis_tendon", "Fibularis Brevis Tendon", "peroneus_brevis",
        CharacterRegion::LeftLowerLeg, restWorld,
        CharacterBoneId::LeftMetatarsal5, {0.1210f, 0.0400f, -0.0020f},
        CharacterBoneId::LeftFibula, {0.1200f, 0.3700f, -0.0060f},
        {{0.1280f, 0.2000f, -0.0100f}, {0.1270f, 0.1000f, -0.0040f}}, 0.0038f, 0.28f, 1.20f, true,
        "lateral ankle compartment", "cord");
    addBilateralTendonExplicit(out, "flexor_hallucis_longus_tendon", "Flexor Hallucis Longus Tendon", "flexor_hallucis_longus",
        CharacterRegion::LeftLowerLeg, restWorld,
        CharacterBoneId::LeftHalluxDistal, {0.0860f, 0.0350f, 0.0720f},
        CharacterBoneId::LeftFibula, {0.1120f, 0.4200f, -0.0220f},
        {{0.0780f, 0.1800f, -0.0300f}, {0.0820f, 0.0800f, 0.0080f}, {0.0850f, 0.0450f, 0.0500f}}, 0.0042f, 0.30f, 1.30f, true,
        "tarsal tunnel", "cord");
    addBilateralTendonExplicit(out, "flexor_digitorum_longus_tendon", "Flexor Digitorum Longus Tendon", "flexor_digitorum_longus",
        CharacterRegion::LeftLowerLeg, restWorld,
        CharacterBoneId::LeftToe5Distal, {0.0900f, 0.0300f, 0.1000f},
        CharacterBoneId::LeftTibia, {0.0920f, 0.4400f, -0.0200f},
        {{0.0760f, 0.2200f, -0.0320f}, {0.0780f, 0.1000f, -0.0020f}, {0.0860f, 0.0550f, 0.0550f}}, 0.0040f, 0.30f, 1.28f, true,
        "tarsal tunnel", "cord");
    addBilateralTendonExplicit(out, "extensor_hallucis_longus_tendon", "Extensor Hallucis Longus Tendon", "extensor_hallucis_longus",
        CharacterRegion::LeftLowerLeg, restWorld,
        CharacterBoneId::LeftHalluxDistal, {0.0860f, 0.0350f, 0.0750f},
        CharacterBoneId::LeftFibula, {0.1120f, 0.4300f, 0.0120f},
        {{0.0980f, 0.2500f, 0.0260f}, {0.0900f, 0.1200f, 0.0400f}, {0.0860f, 0.0600f, 0.0680f}}, 0.0038f, 0.26f, 1.22f, true,
        "dorsal ankle", "cord");
    addBilateralTendonExplicit(out, "extensor_digitorum_longus_tendon", "Extensor Digitorum Longus Tendon", "extensor_digitorum_longus",
        CharacterRegion::LeftLowerLeg, restWorld,
        CharacterBoneId::LeftMetatarsal3, {0.0900f, 0.0400f, 0.0200f},
        CharacterBoneId::LeftTibia, {0.1040f, 0.4560f, 0.0200f},
        {{0.1040f, 0.2600f, 0.0260f}, {0.0980f, 0.1200f, 0.0220f}}, 0.0045f, 0.26f, 1.22f, true,
        "dorsal ankle", "flattened_cord");
    addBilateralTendonExplicit(out, "extensor_digitorum_brevis_tendon", "Extensor Digitorum Brevis Tendon", "extensor_digitorum_brevis",
        CharacterRegion::LeftFoot, restWorld,
        CharacterBoneId::LeftToe3Middle, {0.0980f, 0.0350f, 0.0750f},
        CharacterBoneId::LeftCalcaneus, {0.0980f, 0.0600f, -0.0150f},
        {{0.1000f, 0.0480f, 0.0200f}, {0.0990f, 0.0400f, 0.0520f}}, 0.0030f, 0.22f, 1.10f, true,
        "dorsal foot", "cord");

    addFingerTendons(out, restWorld, true);
    addFingerTendons(out, restWorld, false);
    refineUpperLimbTendons(out, restWorld,
        CharacterUpperLimbLandmarks::build(
            skeleton, CharacterAnatomyProfile::defaultHuman()));
    refineLowerLimbTendons(out, restWorld,
        CharacterLowerLimbLandmarks::build(
            skeleton, CharacterAnatomyProfile::defaultHuman()));
    return out;
}

const TendonDefinition* TendonCatalogue::find(
    const std::vector<TendonDefinition>& tendons, const char* id) {
    if (!id) return nullptr;
    for (const TendonDefinition& t : tendons) {
        if (t.id == id) return &t;
    }
    return nullptr;
}

bool TendonCatalogue::validate(const std::vector<TendonDefinition>& tendons,
                               std::string* error) {
    if (tendons.empty()) {
        if (error) *error = "tendon catalogue is empty";
        return false;
    }
    for (size_t i = 0; i < tendons.size(); ++i) {
        if (!tendons[i].valid()) {
            if (error) *error = "invalid tendon at index " +
                                std::to_string(i) + ": " + tendons[i].id;
            return false;
        }
        for (size_t j = i + 1; j < tendons.size(); ++j) {
            if (tendons[i].id == tendons[j].id) {
                if (error) *error = "duplicate tendon id " + tendons[i].id;
                return false;
            }
        }
    }
    return true;
}
