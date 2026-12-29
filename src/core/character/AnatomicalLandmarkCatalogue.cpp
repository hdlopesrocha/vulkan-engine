#include "src/core/character/AnatomicalLandmarkCatalogue.hpp"

#include "src/core/character/CharacterSkeleton.hpp"

#include <cmath>
#include <algorithm>
#include <string>
#include <vector>

namespace {

glm::vec3 toLocal(const std::array<glm::mat4, kCharacterBoneCount>& world,
                  CharacterBoneId bone, const glm::vec3& worldPoint) {
    return glm::vec3(glm::inverse(world[static_cast<size_t>(bone)]) *
                     glm::vec4(worldPoint, 1.0f));
}

void addLandmark(std::vector<AnatomicalLandmark>& out,
                 const CharacterSkeleton& skeleton,
                 const std::array<glm::mat4, kCharacterBoneCount>& restWorld,
                 const char* key, const char* display, CharacterBoneId bone,
                 const glm::vec3& worldPoint, AnatomicalLayer layer,
                 CharacterRegion region, bool left) {
    AnatomicalLandmark landmark;
    landmark.key = key;
    landmark.displayName = display;
    landmark.bone = bone;
    const glm::vec3 calibratedPoint =
        CharacterSkeleton::calibratedRestPoint(bone, worldPoint);
    const glm::vec3 morphedPoint =
        skeleton.warpNeutralRestPoint(region, calibratedPoint, bone);
    landmark.localPosition = toLocal(restWorld, bone, morphedPoint);
    landmark.layer = layer;
    landmark.region = region;
    landmark.left = left;
    out.push_back(std::move(landmark));
}

void addPair(std::vector<AnatomicalLandmark>& out,
             const CharacterSkeleton& skeleton,
             const std::array<glm::mat4, kCharacterBoneCount>& restWorld,
             const char* baseKey, const char* baseDisplay,
             CharacterBoneId boneLeft, const glm::vec3& worldLeft,
             AnatomicalLayer layer, CharacterRegion regionLeft) {
    addLandmark(out, skeleton, restWorld,
                (std::string("landmark.") + baseKey + ".left").c_str(),
                (std::string(baseDisplay) + " Left").c_str(), boneLeft,
                worldLeft, layer, regionLeft, true);
    const glm::vec3 mirrored(-worldLeft.x, worldLeft.y, worldLeft.z);
    CharacterBoneId boneRight = boneLeft;
    switch (boneLeft) {
        case CharacterBoneId::LeftShoulder: boneRight = CharacterBoneId::RightShoulder; break;
        case CharacterBoneId::LeftElbow: boneRight = CharacterBoneId::RightElbow; break;
        case CharacterBoneId::LeftWrist: boneRight = CharacterBoneId::RightWrist; break;
        case CharacterBoneId::LeftHip: boneRight = CharacterBoneId::RightHip; break;
        case CharacterBoneId::LeftKnee: boneRight = CharacterBoneId::RightKnee; break;
        case CharacterBoneId::LeftAnkle: boneRight = CharacterBoneId::RightAnkle; break;
        case CharacterBoneId::LeftClavicle: boneRight = CharacterBoneId::RightClavicle; break;
        case CharacterBoneId::LeftScapula: boneRight = CharacterBoneId::RightScapula; break;
        case CharacterBoneId::LeftHumerus: boneRight = CharacterBoneId::RightHumerus; break;
        case CharacterBoneId::LeftRadius: boneRight = CharacterBoneId::RightRadius; break;
        case CharacterBoneId::LeftUlna: boneRight = CharacterBoneId::RightUlna; break;
        case CharacterBoneId::LeftRibsUpper: boneRight = CharacterBoneId::RightRibsUpper; break;
        case CharacterBoneId::LeftRibsLower: boneRight = CharacterBoneId::RightRibsLower; break;
        case CharacterBoneId::LeftPatella: boneRight = CharacterBoneId::RightPatella; break;
        case CharacterBoneId::LeftTibia: boneRight = CharacterBoneId::RightTibia; break;
        case CharacterBoneId::LeftFibula: boneRight = CharacterBoneId::RightFibula; break;
        case CharacterBoneId::LeftMetacarpal1: boneRight = CharacterBoneId::RightMetacarpal1; break;
        case CharacterBoneId::LeftMetacarpal2: boneRight = CharacterBoneId::RightMetacarpal2; break;
        case CharacterBoneId::LeftMetacarpal3: boneRight = CharacterBoneId::RightMetacarpal3; break;
        case CharacterBoneId::LeftMetacarpal4: boneRight = CharacterBoneId::RightMetacarpal4; break;
        case CharacterBoneId::LeftMetacarpal5: boneRight = CharacterBoneId::RightMetacarpal5; break;
        case CharacterBoneId::LeftIndexProximal: boneRight = CharacterBoneId::RightIndexProximal; break;
        case CharacterBoneId::LeftMiddleProximal: boneRight = CharacterBoneId::RightMiddleProximal; break;
        case CharacterBoneId::LeftRingProximal: boneRight = CharacterBoneId::RightRingProximal; break;
        case CharacterBoneId::LeftLittleProximal: boneRight = CharacterBoneId::RightLittleProximal; break;
        case CharacterBoneId::LeftThumbProximal: boneRight = CharacterBoneId::RightThumbProximal; break;
        case CharacterBoneId::LeftFemur: boneRight = CharacterBoneId::RightFemur; break;
        case CharacterBoneId::LeftTarsals: boneRight = CharacterBoneId::RightTarsals; break;
        case CharacterBoneId::LeftMetatarsal1: boneRight = CharacterBoneId::RightMetatarsal1; break;
        case CharacterBoneId::LeftMetatarsal5: boneRight = CharacterBoneId::RightMetatarsal5; break;
        default: break;
    }
    CharacterRegion regionRight = regionLeft;
    switch (regionLeft) {
        case CharacterRegion::LeftUpperArm: regionRight = CharacterRegion::RightUpperArm; break;
        case CharacterRegion::LeftForearm: regionRight = CharacterRegion::RightForearm; break;
        case CharacterRegion::LeftHand: regionRight = CharacterRegion::RightHand; break;
        case CharacterRegion::LeftThigh: regionRight = CharacterRegion::RightThigh; break;
        case CharacterRegion::LeftLowerLeg: regionRight = CharacterRegion::RightLowerLeg; break;
        case CharacterRegion::LeftFoot: regionRight = CharacterRegion::RightFoot; break;
        case CharacterRegion::LeftEye: regionRight = CharacterRegion::RightEye; break;
        default: break;
    }
    addLandmark(out, skeleton, restWorld,
                (std::string("landmark.") + baseKey + ".right").c_str(),
                (std::string(baseDisplay) + " Right").c_str(), boneRight,
                mirrored, layer, regionRight, false);
}

}  // namespace

std::vector<AnatomicalLandmark> AnatomicalLandmarkCatalogue::createDefaultHuman(
    const CharacterSkeleton& skeleton) {
    const auto restWorld = skeleton.restWorld();
    std::vector<AnatomicalLandmark> out;
    out.reserve(90);

    // Joint centers / bony landmarks.
    addPair(out, skeleton, restWorld, "shoulder", "Shoulder Joint",
            CharacterBoneId::LeftShoulder, {0.205f, 1.48f, 0.0f},
            AnatomicalLayer::Bone, CharacterRegion::LeftUpperArm);
    addPair(out, skeleton, restWorld, "elbow", "Elbow", CharacterBoneId::LeftElbow,
            {0.205f, 1.21f, 0.0f}, AnatomicalLayer::Bone,
            CharacterRegion::LeftForearm);
    addPair(out, skeleton, restWorld, "wrist", "Wrist", CharacterBoneId::LeftWrist,
            {0.205f, 0.97f, 0.0f}, AnatomicalLayer::Bone,
            CharacterRegion::LeftHand);
    addPair(out, skeleton, restWorld, "hip", "Hip Joint", CharacterBoneId::LeftHip,
            {0.09f, 0.95f, 0.0f}, AnatomicalLayer::Bone,
            CharacterRegion::LeftThigh);
    addPair(out, skeleton, restWorld, "patella", "Patella", CharacterBoneId::LeftPatella,
            {0.09f, 0.505f, 0.052f}, AnatomicalLayer::Bone,
            CharacterRegion::LeftThigh);
    addPair(out, skeleton, restWorld, "ankle", "Ankle", CharacterBoneId::LeftAnkle,
            {0.09f, 0.08f, 0.0f}, AnatomicalLayer::Bone,
            CharacterRegion::LeftFoot);
    addPair(out, skeleton, restWorld, "clavicle", "Clavicle", CharacterBoneId::LeftClavicle,
            {0.045f, 1.495f, 0.075f}, AnatomicalLayer::Bone,
            CharacterRegion::Thorax);
    addPair(out, skeleton, restWorld, "clavicle_acromion", "Acromioclavicular Joint",
            CharacterBoneId::LeftClavicle, {0.185f, 1.50f, 0.032f},
            AnatomicalLayer::Bone, CharacterRegion::Thorax);
    addPair(out, skeleton, restWorld, "scapula_spine", "Scapular Spine",
            CharacterBoneId::LeftScapula, {0.15f, 1.48f, -0.075f},
            AnatomicalLayer::Bone, CharacterRegion::Thorax);
    addPair(out, skeleton, restWorld, "scapula_inferior_angle", "Scapula Inferior Angle",
            CharacterBoneId::LeftScapula, {0.13f, 1.39f, -0.085f},
            AnatomicalLayer::Bone, CharacterRegion::Thorax);
    addPair(out, skeleton, restWorld, "rib_upper", "Upper Rib",
            CharacterBoneId::LeftRibsUpper, {0.12f, 1.40f, 0.045f},
            AnatomicalLayer::Bone, CharacterRegion::Thorax);
    addPair(out, skeleton, restWorld, "rib_lower", "Lower Rib",
            CharacterBoneId::LeftRibsLower, {0.125f, 1.32f, 0.045f},
            AnatomicalLayer::Bone, CharacterRegion::Thorax);
    addLandmark(out, skeleton, restWorld, "landmark.sternum_notch", "Suprasternal Notch",
                CharacterBoneId::Sternum, {0.0f, 1.49f, 0.10f},
                AnatomicalLayer::Bone, CharacterRegion::Thorax, false);
    addLandmark(out, skeleton, restWorld, "landmark.sternum_body", "Sternum Body",
                CharacterBoneId::Sternum, {0.0f, 1.42f, 0.105f},
                AnatomicalLayer::Bone, CharacterRegion::Thorax, false);
    addLandmark(out, skeleton, restWorld, "landmark.sacrum", "Sacrum",
                CharacterBoneId::Sacrum, {0.0f, 0.92f, -0.025f},
                AnatomicalLayer::Bone, CharacterRegion::Pelvis, false);

    // Knuckles / finger joints.
    addPair(out, skeleton, restWorld, "knuckle_thumb", "Thumb Knuckle",
            CharacterBoneId::LeftThumbProximal, {0.247f, 0.905f, 0.020f},
            AnatomicalLayer::Tendon, CharacterRegion::LeftThumb);
    addPair(out, skeleton, restWorld, "knuckle_index", "Index Knuckle",
            CharacterBoneId::LeftIndexProximal, {0.229f, 0.895f, 0.006f},
            AnatomicalLayer::Tendon, CharacterRegion::LeftIndexFinger);
    addPair(out, skeleton, restWorld, "knuckle_middle", "Middle Knuckle",
            CharacterBoneId::LeftMiddleProximal, {0.212f, 0.892f, 0.006f},
            AnatomicalLayer::Tendon, CharacterRegion::LeftMiddleFinger);
    addPair(out, skeleton, restWorld, "knuckle_ring", "Ring Knuckle",
            CharacterBoneId::LeftRingProximal, {0.195f, 0.896f, 0.004f},
            AnatomicalLayer::Tendon, CharacterRegion::LeftRingFinger);
    addPair(out, skeleton, restWorld, "knuckle_little", "Little Knuckle",
            CharacterBoneId::LeftLittleProximal, {0.178f, 0.902f, 0.002f},
            AnatomicalLayer::Tendon, CharacterRegion::LeftLittleFinger);

    // Head / facial surface landmarks.
    addLandmark(out, skeleton, restWorld, "landmark.head_vertex", "Head Vertex",
                CharacterBoneId::Skull, {0.0f, 1.81f, 0.0f},
                AnatomicalLayer::Bone, CharacterRegion::Head, false);
    addLandmark(out, skeleton, restWorld, "landmark.eye_left", "Left Eye Center",
                CharacterBoneId::Skull, {0.032f, 1.735f, 0.080f},
                AnatomicalLayer::Eye, CharacterRegion::LeftEye, true);
    addLandmark(out, skeleton, restWorld, "landmark.eye_right", "Right Eye Center",
                CharacterBoneId::Skull, {-0.032f, 1.735f, 0.080f},
                AnatomicalLayer::Eye, CharacterRegion::RightEye, false);
    addLandmark(out, skeleton, restWorld, "landmark.ear_left", "Left Ear",
                CharacterBoneId::Skull, {0.095f, 1.72f, 0.005f},
                AnatomicalLayer::FacialFatCartilage, CharacterRegion::LeftEar,
                true);
    addLandmark(out, skeleton, restWorld, "landmark.ear_right", "Right Ear",
                CharacterBoneId::Skull, {-0.095f, 1.72f, 0.005f},
                AnatomicalLayer::FacialFatCartilage, CharacterRegion::RightEar,
                false);
    addLandmark(out, skeleton, restWorld, "landmark.nose_tip", "Nose Tip",
                CharacterBoneId::Skull, {0.0f, 1.705f, 0.118f},
                AnatomicalLayer::FacialFatCartilage, CharacterRegion::Nose,
                false);
    addLandmark(out, skeleton, restWorld, "landmark.mouth_center", "Mouth Center",
                CharacterBoneId::Skull, {0.0f, 1.672f, 0.101f},
                AnatomicalLayer::SkinEpidermis, CharacterRegion::Mouth, false);
    addLandmark(out, skeleton, restWorld, "landmark.mandible_chin", "Chin",
                CharacterBoneId::Mandible, {0.0f, 1.62f, 0.09f},
                AnatomicalLayer::Bone, CharacterRegion::Face, false);

    // Lower limb bony landmarks.
    addPair(out, skeleton, restWorld, "femur_trochanter", "Greater Trochanter",
            CharacterBoneId::LeftFemur, {0.115f, 0.92f, -0.01f},
            AnatomicalLayer::Bone, CharacterRegion::LeftThigh);
    addPair(out, skeleton, restWorld, "tibia_tuberosity", "Tibial Tuberosity",
            CharacterBoneId::LeftTibia, {0.09f, 0.435f, 0.045f},
            AnatomicalLayer::Bone, CharacterRegion::LeftLowerLeg);
    addPair(out, skeleton, restWorld, "heel", "Heel", CharacterBoneId::LeftTarsals,
            {0.09f, 0.035f, -0.06f}, AnatomicalLayer::Bone,
            CharacterRegion::LeftFoot);
    addPair(out, skeleton, restWorld, "ball_of_foot", "Ball of Foot",
            CharacterBoneId::LeftMetatarsal1, {0.068f, 0.028f, 0.05f},
            AnatomicalLayer::Bone, CharacterRegion::LeftFootToes);
    addPair(out, skeleton, restWorld, "toe_tip_5", "Little Toe Tip",
            CharacterBoneId::LeftMetatarsal5, {0.121f, 0.022f, 0.061f},
            AnatomicalLayer::Bone, CharacterRegion::LeftFootToes);

    // Muscle insertions and tendon attachment landmarks.
    addPair(out, skeleton, restWorld, "insertion_achilles", "Achilles Insertion",
            CharacterBoneId::LeftTarsals, {0.09f, 0.045f, -0.058f},
            AnatomicalLayer::Tendon, CharacterRegion::LeftFoot);
    addPair(out, skeleton, restWorld, "insertion_patellar_tendon",
            "Patellar Tendon Insertion", CharacterBoneId::LeftTibia,
            {0.09f, 0.435f, 0.045f}, AnatomicalLayer::Tendon,
            CharacterRegion::LeftLowerLeg);
    addPair(out, skeleton, restWorld, "insertion_quadriceps", "Quadriceps Insertion",
            CharacterBoneId::LeftPatella, {0.09f, 0.515f, 0.055f},
            AnatomicalLayer::Tendon, CharacterRegion::LeftThigh);
    addPair(out, skeleton, restWorld, "insertion_biceps", "Biceps Insertion",
            CharacterBoneId::LeftRadius, {0.222f, 1.19f, 0.018f},
            AnatomicalLayer::Tendon, CharacterRegion::LeftForearm);
    addPair(out, skeleton, restWorld, "insertion_deltoid", "Deltoid Insertion",
            CharacterBoneId::LeftHumerus, {0.228f, 1.345f, 0.0f},
            AnatomicalLayer::Tendon, CharacterRegion::LeftUpperArm);
    addPair(out, skeleton, restWorld, "insertion_pectoralis_major",
            "Pectoralis Major Insertion", CharacterBoneId::LeftHumerus,
            {0.188f, 1.435f, 0.028f}, AnatomicalLayer::Tendon,
            CharacterRegion::LeftUpperArm);
    addPair(out, skeleton, restWorld, "insertion_trapezius", "Trapezius Insertion",
            CharacterBoneId::LeftScapula, {0.165f, 1.48f, -0.062f},
            AnatomicalLayer::Tendon, CharacterRegion::Thorax);
    addPair(out, skeleton, restWorld, "insertion_gluteus_maximus",
            "Gluteus Maximus Insertion", CharacterBoneId::LeftFemur,
            {0.108f, 0.865f, -0.03f}, AnatomicalLayer::Tendon,
            CharacterRegion::LeftThigh);
    addPair(out, skeleton, restWorld, "insertion_tibialis_anterior",
            "Tibialis Anterior Insertion", CharacterBoneId::LeftMetatarsal1,
            {0.076f, 0.046f, 0.018f}, AnatomicalLayer::Tendon,
            CharacterRegion::LeftFoot);
    addPair(out, skeleton, restWorld, "insertion_gastrocnemius",
            "Gastrocnemius Insertion", CharacterBoneId::LeftTarsals,
            {0.09f, 0.056f, -0.055f}, AnatomicalLayer::Tendon,
            CharacterRegion::LeftLowerLeg);

    return out;
}

const AnatomicalLandmark* AnatomicalLandmarkCatalogue::find(
    const std::vector<AnatomicalLandmark>& landmarks, const char* key) {
    if (!key) return nullptr;
    for (const AnatomicalLandmark& landmark : landmarks) {
        if (landmark.key == key) return &landmark;
    }
    return nullptr;
}

bool AnatomicalLandmarkCatalogue::validate(
    const std::vector<AnatomicalLandmark>& landmarks, std::string* error) {
    if (landmarks.empty()) {
        if (error) *error = "landmark catalogue is empty";
        return false;
    }
    for (size_t i = 0; i < landmarks.size(); ++i) {
        const AnatomicalLandmark& l = landmarks[i];
        if (l.key.empty() || l.displayName.empty()) {
            if (error) *error = "empty landmark key/display name";
            return false;
        }
        if (!std::isfinite(l.localPosition.x) ||
            !std::isfinite(l.localPosition.y) ||
            !std::isfinite(l.localPosition.z)) {
            if (error) *error = "non-finite landmark " + l.key;
            return false;
        }
        if (l.bone == CharacterBoneId::Count) {
            if (error) *error = "invalid bone on landmark " + l.key;
            return false;
        }
        for (size_t j = i + 1; j < landmarks.size(); ++j) {
            if (landmarks[i].key == landmarks[j].key) {
                if (error) *error = "duplicate landmark key " + l.key;
                return false;
            }
        }
    }
    return true;
}
