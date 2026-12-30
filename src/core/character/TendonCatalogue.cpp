#include "src/core/character/TendonCatalogue.hpp"

#include <algorithm>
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
            glm::vec3 p = glm::vec3(
                restWorld[static_cast<size_t>(bone)][3]);
            if (!leftSide) p = mirrorPoint(p);
            return p;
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

    addFingerTendons(out, restWorld, true);
    addFingerTendons(out, restWorld, false);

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
