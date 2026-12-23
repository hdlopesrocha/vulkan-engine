#include "src/core/character/CharacterBoneId.hpp"

#include <cstring>

namespace {

struct BoneNameEntry {
    const char* key;
    const char* displayName;
};

const BoneNameEntry kBoneNames[] = {
    {"skeleton.root", "Root"},
    {"skeleton.pelvis", "Pelvis"},
    {"skeleton.spine", "Spine"},
    {"skeleton.chest", "Chest"},
    {"skeleton.neck", "Neck"},
    {"skeleton.head", "Head"},
    {"skeleton.arm.left.shoulder", "Left Shoulder"},
    {"skeleton.arm.left.elbow", "Left Elbow"},
    {"skeleton.arm.left.wrist", "Left Wrist"},
    {"skeleton.arm.right.shoulder", "Right Shoulder"},
    {"skeleton.arm.right.elbow", "Right Elbow"},
    {"skeleton.arm.right.wrist", "Right Wrist"},
    {"skeleton.leg.left.hip", "Left Hip"},
    {"skeleton.leg.left.knee", "Left Knee"},
    {"skeleton.leg.left.ankle", "Left Ankle"},
    {"skeleton.leg.right.hip", "Right Hip"},
    {"skeleton.leg.right.knee", "Right Knee"},
    {"skeleton.leg.right.ankle", "Right Ankle"},
    {"skeleton.skull", "Skull"},
    {"skeleton.mandible", "Mandible"},
    {"skeleton.spine.sacrum", "Sacrum"},
    {"skeleton.spine.cervical.1", "Cervical 1"},
    {"skeleton.spine.cervical.2", "Cervical 2"},
    {"skeleton.spine.cervical.3", "Cervical 3"},
    {"skeleton.spine.thoracic.1", "Thoracic 1"},
    {"skeleton.spine.thoracic.2", "Thoracic 2"},
    {"skeleton.spine.thoracic.3", "Thoracic 3"},
    {"skeleton.spine.lumbar.1", "Lumbar 1"},
    {"skeleton.spine.lumbar.2", "Lumbar 2"},
    {"skeleton.spine.lumbar.3", "Lumbar 3"},
    {"skeleton.ribs.left.upper", "Left Upper Ribs"},
    {"skeleton.ribs.left.lower", "Left Lower Ribs"},
    {"skeleton.ribs.right.upper", "Right Upper Ribs"},
    {"skeleton.ribs.right.lower", "Right Lower Ribs"},
    {"skeleton.sternum", "Sternum"},
    {"skeleton.arm.left.clavicle", "Left Clavicle"},
    {"skeleton.arm.right.clavicle", "Right Clavicle"},
    {"skeleton.arm.left.scapula", "Left Scapula"},
    {"skeleton.arm.right.scapula", "Right Scapula"},
    {"skeleton.arm.left.humerus", "Left Humerus"},
    {"skeleton.arm.right.humerus", "Right Humerus"},
    {"skeleton.arm.left.radius", "Left Radius"},
    {"skeleton.arm.right.radius", "Right Radius"},
    {"skeleton.arm.left.ulna", "Left Ulna"},
    {"skeleton.arm.right.ulna", "Right Ulna"},
    {"skeleton.hand.left.carpals", "Left Carpals"},
    {"skeleton.hand.right.carpals", "Right Carpals"},
    {"skeleton.hand.left.metacarpal.1", "Left Metacarpal 1"},
    {"skeleton.hand.left.metacarpal.2", "Left Metacarpal 2"},
    {"skeleton.hand.left.metacarpal.3", "Left Metacarpal 3"},
    {"skeleton.hand.left.metacarpal.4", "Left Metacarpal 4"},
    {"skeleton.hand.left.metacarpal.5", "Left Metacarpal 5"},
    {"skeleton.hand.right.metacarpal.1", "Right Metacarpal 1"},
    {"skeleton.hand.right.metacarpal.2", "Right Metacarpal 2"},
    {"skeleton.hand.right.metacarpal.3", "Right Metacarpal 3"},
    {"skeleton.hand.right.metacarpal.4", "Right Metacarpal 4"},
    {"skeleton.hand.right.metacarpal.5", "Right Metacarpal 5"},
    {"skeleton.hand.left.thumb.proximal", "Left Thumb Proximal"},
    {"skeleton.hand.left.thumb.distal", "Left Thumb Distal"},
    {"skeleton.hand.right.thumb.proximal", "Right Thumb Proximal"},
    {"skeleton.hand.right.thumb.distal", "Right Thumb Distal"},
    {"skeleton.hand.left.index.proximal", "Left Index Proximal"},
    {"skeleton.hand.left.index.middle", "Left Index Middle"},
    {"skeleton.hand.left.index.distal", "Left Index Distal"},
    {"skeleton.hand.right.index.proximal", "Right Index Proximal"},
    {"skeleton.hand.right.index.middle", "Right Index Middle"},
    {"skeleton.hand.right.index.distal", "Right Index Distal"},
    {"skeleton.hand.left.middle.proximal", "Left Middle Proximal"},
    {"skeleton.hand.left.middle.middle", "Left Middle Middle"},
    {"skeleton.hand.left.middle.distal", "Left Middle Distal"},
    {"skeleton.hand.right.middle.proximal", "Right Middle Proximal"},
    {"skeleton.hand.right.middle.middle", "Right Middle Middle"},
    {"skeleton.hand.right.middle.distal", "Right Middle Distal"},
    {"skeleton.hand.left.ring.proximal", "Left Ring Proximal"},
    {"skeleton.hand.left.ring.middle", "Left Ring Middle"},
    {"skeleton.hand.left.ring.distal", "Left Ring Distal"},
    {"skeleton.hand.right.ring.proximal", "Right Ring Proximal"},
    {"skeleton.hand.right.ring.middle", "Right Ring Middle"},
    {"skeleton.hand.right.ring.distal", "Right Ring Distal"},
    {"skeleton.hand.left.little.proximal", "Left Little Proximal"},
    {"skeleton.hand.left.little.middle", "Left Little Middle"},
    {"skeleton.hand.left.little.distal", "Left Little Distal"},
    {"skeleton.hand.right.little.proximal", "Right Little Proximal"},
    {"skeleton.hand.right.little.middle", "Right Little Middle"},
    {"skeleton.hand.right.little.distal", "Right Little Distal"},
    {"skeleton.leg.left.femur", "Left Femur"},
    {"skeleton.leg.right.femur", "Right Femur"},
    {"skeleton.leg.left.patella", "Left Patella"},
    {"skeleton.leg.right.patella", "Right Patella"},
    {"skeleton.leg.left.tibia", "Left Tibia"},
    {"skeleton.leg.right.tibia", "Right Tibia"},
    {"skeleton.leg.left.fibula", "Left Fibula"},
    {"skeleton.leg.right.fibula", "Right Fibula"},
    {"skeleton.leg.left.tarsals", "Left Tarsals"},
    {"skeleton.leg.right.tarsals", "Right Tarsals"},
    {"skeleton.leg.left.metatarsal.1", "Left Metatarsal 1"},
    {"skeleton.leg.left.metatarsal.2", "Left Metatarsal 2"},
    {"skeleton.leg.left.metatarsal.3", "Left Metatarsal 3"},
    {"skeleton.leg.left.metatarsal.4", "Left Metatarsal 4"},
    {"skeleton.leg.left.metatarsal.5", "Left Metatarsal 5"},
    {"skeleton.leg.right.metatarsal.1", "Right Metatarsal 1"},
    {"skeleton.leg.right.metatarsal.2", "Right Metatarsal 2"},
    {"skeleton.leg.right.metatarsal.3", "Right Metatarsal 3"},
    {"skeleton.leg.right.metatarsal.4", "Right Metatarsal 4"},
    {"skeleton.leg.right.metatarsal.5", "Right Metatarsal 5"},
    {"skeleton.leg.left.hallux.proximal", "Left Hallux Proximal"},
    {"skeleton.leg.left.hallux.distal", "Left Hallux Distal"},
    {"skeleton.leg.right.hallux.proximal", "Right Hallux Proximal"},
    {"skeleton.leg.right.hallux.distal", "Right Hallux Distal"},
    {"skeleton.leg.left.toe2.proximal", "Left Toe 2 Proximal"},
    {"skeleton.leg.left.toe2.middle", "Left Toe 2 Middle"},
    {"skeleton.leg.left.toe2.distal", "Left Toe 2 Distal"},
    {"skeleton.leg.right.toe2.proximal", "Right Toe 2 Proximal"},
    {"skeleton.leg.right.toe2.middle", "Right Toe 2 Middle"},
    {"skeleton.leg.right.toe2.distal", "Right Toe 2 Distal"},
    {"skeleton.leg.left.toe3.proximal", "Left Toe 3 Proximal"},
    {"skeleton.leg.left.toe3.middle", "Left Toe 3 Middle"},
    {"skeleton.leg.left.toe3.distal", "Left Toe 3 Distal"},
    {"skeleton.leg.right.toe3.proximal", "Right Toe 3 Proximal"},
    {"skeleton.leg.right.toe3.middle", "Right Toe 3 Middle"},
    {"skeleton.leg.right.toe3.distal", "Right Toe 3 Distal"},
    {"skeleton.leg.left.toe4.proximal", "Left Toe 4 Proximal"},
    {"skeleton.leg.left.toe4.middle", "Left Toe 4 Middle"},
    {"skeleton.leg.left.toe4.distal", "Left Toe 4 Distal"},
    {"skeleton.leg.right.toe4.proximal", "Right Toe 4 Proximal"},
    {"skeleton.leg.right.toe4.middle", "Right Toe 4 Middle"},
    {"skeleton.leg.right.toe4.distal", "Right Toe 4 Distal"},
    {"skeleton.leg.left.toe5.proximal", "Left Toe 5 Proximal"},
    {"skeleton.leg.left.toe5.middle", "Left Toe 5 Middle"},
    {"skeleton.leg.left.toe5.distal", "Left Toe 5 Distal"},
    {"skeleton.leg.right.toe5.proximal", "Right Toe 5 Proximal"},
    {"skeleton.leg.right.toe5.middle", "Right Toe 5 Middle"},
    {"skeleton.leg.right.toe5.distal", "Right Toe 5 Distal"},
};

static_assert(sizeof(kBoneNames) / sizeof(kBoneNames[0]) ==
                  kCharacterBoneCount,
              "Bone name table must cover every CharacterBoneId");

}  // namespace

const char* characterBoneKey(CharacterBoneId bone) {
    const size_t index = static_cast<size_t>(bone);
    if (index >= kCharacterBoneCount) return "skeleton.unknown";
    return kBoneNames[index].key;
}

const char* characterBoneDisplayName(CharacterBoneId bone) {
    const size_t index = static_cast<size_t>(bone);
    if (index >= kCharacterBoneCount) return "Unknown";
    return kBoneNames[index].displayName;
}

bool characterBoneFromKey(const char* key, CharacterBoneId& out) {
    if (!key) return false;
    for (size_t i = 0; i < kCharacterBoneCount; ++i) {
        if (std::strcmp(key, kBoneNames[i].key) == 0) {
            out = static_cast<CharacterBoneId>(i);
            return true;
        }
    }
    return false;
}

bool characterBoneIsLeft(CharacterBoneId bone) {
    switch (bone) {
        case CharacterBoneId::LeftShoulder:
        case CharacterBoneId::LeftElbow:
        case CharacterBoneId::LeftWrist:
        case CharacterBoneId::LeftHip:
        case CharacterBoneId::LeftKnee:
        case CharacterBoneId::LeftAnkle:
        case CharacterBoneId::LeftRibsUpper:
        case CharacterBoneId::LeftRibsLower:
        case CharacterBoneId::LeftClavicle:
        case CharacterBoneId::LeftScapula:
        case CharacterBoneId::LeftHumerus:
        case CharacterBoneId::LeftRadius:
        case CharacterBoneId::LeftUlna:
        case CharacterBoneId::LeftCarpals:
        case CharacterBoneId::LeftMetacarpal1:
        case CharacterBoneId::LeftMetacarpal2:
        case CharacterBoneId::LeftMetacarpal3:
        case CharacterBoneId::LeftMetacarpal4:
        case CharacterBoneId::LeftMetacarpal5:
        case CharacterBoneId::LeftThumbProximal:
        case CharacterBoneId::LeftThumbDistal:
        case CharacterBoneId::LeftIndexProximal:
        case CharacterBoneId::LeftIndexMiddle:
        case CharacterBoneId::LeftIndexDistal:
        case CharacterBoneId::LeftMiddleProximal:
        case CharacterBoneId::LeftMiddleMiddle:
        case CharacterBoneId::LeftMiddleDistal:
        case CharacterBoneId::LeftRingProximal:
        case CharacterBoneId::LeftRingMiddle:
        case CharacterBoneId::LeftRingDistal:
        case CharacterBoneId::LeftLittleProximal:
        case CharacterBoneId::LeftLittleMiddle:
        case CharacterBoneId::LeftLittleDistal:
        case CharacterBoneId::LeftFemur:
        case CharacterBoneId::LeftPatella:
        case CharacterBoneId::LeftTibia:
        case CharacterBoneId::LeftFibula:
        case CharacterBoneId::LeftTarsals:
        case CharacterBoneId::LeftMetatarsal1:
        case CharacterBoneId::LeftMetatarsal2:
        case CharacterBoneId::LeftMetatarsal3:
        case CharacterBoneId::LeftMetatarsal4:
        case CharacterBoneId::LeftMetatarsal5:
        case CharacterBoneId::LeftHalluxProximal:
        case CharacterBoneId::LeftHalluxDistal:
        case CharacterBoneId::LeftToe2Proximal:
        case CharacterBoneId::LeftToe2Middle:
        case CharacterBoneId::LeftToe2Distal:
        case CharacterBoneId::LeftToe3Proximal:
        case CharacterBoneId::LeftToe3Middle:
        case CharacterBoneId::LeftToe3Distal:
        case CharacterBoneId::LeftToe4Proximal:
        case CharacterBoneId::LeftToe4Middle:
        case CharacterBoneId::LeftToe4Distal:
        case CharacterBoneId::LeftToe5Proximal:
        case CharacterBoneId::LeftToe5Middle:
        case CharacterBoneId::LeftToe5Distal:
            return true;
        default:
            return false;
    }
}

bool characterBoneIsFinger(CharacterBoneId bone) {
    const uint32_t value = static_cast<uint32_t>(bone);
    return value >= static_cast<uint32_t>(CharacterBoneId::LeftThumbProximal) &&
           value <= static_cast<uint32_t>(CharacterBoneId::RightLittleDistal);
}

bool characterBoneIsToe(CharacterBoneId bone) {
    const uint32_t value = static_cast<uint32_t>(bone);
    return value >= static_cast<uint32_t>(CharacterBoneId::LeftHalluxProximal) &&
           value <= static_cast<uint32_t>(CharacterBoneId::RightToe5Distal);
}
