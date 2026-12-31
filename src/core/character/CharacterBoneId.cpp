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
    {"skeleton.spine.coccyx", "Coccyx"},
    {"skeleton.spine.cervical.4", "Cervical 4"},
    {"skeleton.spine.cervical.5", "Cervical 5"},
    {"skeleton.spine.cervical.6", "Cervical 6"},
    {"skeleton.spine.cervical.7", "Cervical 7"},
    {"skeleton.spine.thoracic.4", "Thoracic 4"},
    {"skeleton.spine.thoracic.5", "Thoracic 5"},
    {"skeleton.spine.thoracic.6", "Thoracic 6"},
    {"skeleton.spine.thoracic.7", "Thoracic 7"},
    {"skeleton.spine.thoracic.8", "Thoracic 8"},
    {"skeleton.spine.thoracic.9", "Thoracic 9"},
    {"skeleton.spine.thoracic.10", "Thoracic 10"},
    {"skeleton.spine.thoracic.11", "Thoracic 11"},
    {"skeleton.spine.thoracic.12", "Thoracic 12"},
    {"skeleton.spine.lumbar.4", "Lumbar 4"},
    {"skeleton.spine.lumbar.5", "Lumbar 5"},
    {"skeleton.ribs.left.1", "Left Rib 1"},
    {"skeleton.ribs.left.2", "Left Rib 2"},
    {"skeleton.ribs.left.3", "Left Rib 3"},
    {"skeleton.ribs.left.4", "Left Rib 4"},
    {"skeleton.ribs.left.5", "Left Rib 5"},
    {"skeleton.ribs.left.6", "Left Rib 6"},
    {"skeleton.ribs.left.7", "Left Rib 7"},
    {"skeleton.ribs.left.8", "Left Rib 8"},
    {"skeleton.ribs.left.9", "Left Rib 9"},
    {"skeleton.ribs.left.10", "Left Rib 10"},
    {"skeleton.ribs.left.11", "Left Rib 11"},
    {"skeleton.ribs.left.12", "Left Rib 12"},
    {"skeleton.ribs.right.1", "Right Rib 1"},
    {"skeleton.ribs.right.2", "Right Rib 2"},
    {"skeleton.ribs.right.3", "Right Rib 3"},
    {"skeleton.ribs.right.4", "Right Rib 4"},
    {"skeleton.ribs.right.5", "Right Rib 5"},
    {"skeleton.ribs.right.6", "Right Rib 6"},
    {"skeleton.ribs.right.7", "Right Rib 7"},
    {"skeleton.ribs.right.8", "Right Rib 8"},
    {"skeleton.ribs.right.9", "Right Rib 9"},
    {"skeleton.ribs.right.10", "Right Rib 10"},
    {"skeleton.ribs.right.11", "Right Rib 11"},
    {"skeleton.ribs.right.12", "Right Rib 12"},
    {"skeleton.skull.frontal", "Frontal Bone"},
    {"skeleton.skull.parietal.left", "Left Parietal Bone"},
    {"skeleton.skull.parietal.right", "Right Parietal Bone"},
    {"skeleton.skull.occipital", "Occipital Bone"},
    {"skeleton.skull.temporal.left", "Left Temporal Bone"},
    {"skeleton.skull.temporal.right", "Right Temporal Bone"},
    {"skeleton.skull.sphenoid", "Sphenoid Bone"},
    {"skeleton.skull.ethmoid", "Ethmoid Bone"},
    {"skeleton.skull.zygomatic.left", "Left Zygomatic Bone"},
    {"skeleton.skull.zygomatic.right", "Right Zygomatic Bone"},
    {"skeleton.skull.maxilla.left", "Left Maxilla"},
    {"skeleton.skull.maxilla.right", "Right Maxilla"},
    {"skeleton.skull.nasal.left", "Left Nasal Bone"},
    {"skeleton.skull.nasal.right", "Right Nasal Bone"},
    {"skeleton.skull.lacrimal.left", "Left Lacrimal Bone"},
    {"skeleton.skull.lacrimal.right", "Right Lacrimal Bone"},
    {"skeleton.skull.palatine.left", "Left Palatine Bone"},
    {"skeleton.skull.palatine.right", "Right Palatine Bone"},
    {"skeleton.skull.inferior-concha.left", "Left Inferior Nasal Concha"},
    {"skeleton.skull.inferior-concha.right", "Right Inferior Nasal Concha"},
    {"skeleton.skull.vomer", "Vomer"},
    {"skeleton.hyoid", "Hyoid Bone"},
    {"skeleton.ear.malleus.left", "Left Malleus"},
    {"skeleton.ear.incus.left", "Left Incus"},
    {"skeleton.ear.stapes.left", "Left Stapes"},
    {"skeleton.ear.malleus.right", "Right Malleus"},
    {"skeleton.ear.incus.right", "Right Incus"},
    {"skeleton.ear.stapes.right", "Right Stapes"},
    {"skeleton.pelvis.ilium.left", "Left Ilium"},
    {"skeleton.pelvis.ilium.right", "Right Ilium"},
    {"skeleton.pelvis.ischium.left", "Left Ischium"},
    {"skeleton.pelvis.ischium.right", "Right Ischium"},
    {"skeleton.pelvis.pubis.left", "Left Pubis"},
    {"skeleton.pelvis.pubis.right", "Right Pubis"},
    {"skeleton.hand.left.scaphoid", "Left Scaphoid"},
    {"skeleton.hand.left.lunate", "Left Lunate"},
    {"skeleton.hand.left.triquetrum", "Left Triquetrum"},
    {"skeleton.hand.left.pisiform", "Left Pisiform"},
    {"skeleton.hand.left.trapezium", "Left Trapezium"},
    {"skeleton.hand.left.trapezoid", "Left Trapezoid"},
    {"skeleton.hand.left.capitate", "Left Capitate"},
    {"skeleton.hand.left.hamate", "Left Hamate"},
    {"skeleton.hand.right.scaphoid", "Right Scaphoid"},
    {"skeleton.hand.right.lunate", "Right Lunate"},
    {"skeleton.hand.right.triquetrum", "Right Triquetrum"},
    {"skeleton.hand.right.pisiform", "Right Pisiform"},
    {"skeleton.hand.right.trapezium", "Right Trapezium"},
    {"skeleton.hand.right.trapezoid", "Right Trapezoid"},
    {"skeleton.hand.right.capitate", "Right Capitate"},
    {"skeleton.hand.right.hamate", "Right Hamate"},
    {"skeleton.foot.left.talus", "Left Talus"},
    {"skeleton.foot.left.calcaneus", "Left Calcaneus"},
    {"skeleton.foot.left.navicular", "Left Navicular"},
    {"skeleton.foot.left.cuboid", "Left Cuboid"},
    {"skeleton.foot.left.medialcuneiform", "Left Medial Cuneiform"},
    {"skeleton.foot.left.intermediatecuneiform", "Left Intermediate Cuneiform"},
    {"skeleton.foot.left.lateralcuneiform", "Left Lateral Cuneiform"},
    {"skeleton.foot.right.talus", "Right Talus"},
    {"skeleton.foot.right.calcaneus", "Right Calcaneus"},
    {"skeleton.foot.right.navicular", "Right Navicular"},
    {"skeleton.foot.right.cuboid", "Right Cuboid"},
    {"skeleton.foot.right.medialcuneiform", "Right Medial Cuneiform"},
    {"skeleton.foot.right.intermediatecuneiform", "Right Intermediate Cuneiform"},
    {"skeleton.foot.right.lateralcuneiform", "Right Lateral Cuneiform"},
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
        case CharacterBoneId::LeftRib1:
        case CharacterBoneId::LeftRib2:
        case CharacterBoneId::LeftRib3:
        case CharacterBoneId::LeftRib4:
        case CharacterBoneId::LeftRib5:
        case CharacterBoneId::LeftRib6:
        case CharacterBoneId::LeftRib7:
        case CharacterBoneId::LeftRib8:
        case CharacterBoneId::LeftRib9:
        case CharacterBoneId::LeftRib10:
        case CharacterBoneId::LeftRib11:
        case CharacterBoneId::LeftRib12:
        case CharacterBoneId::LeftParietal:
        case CharacterBoneId::LeftTemporal:
        case CharacterBoneId::LeftZygomatic:
        case CharacterBoneId::LeftMaxilla:
        case CharacterBoneId::LeftNasal:
        case CharacterBoneId::LeftLacrimal:
        case CharacterBoneId::LeftPalatine:
        case CharacterBoneId::LeftInferiorNasalConcha:
        case CharacterBoneId::LeftMalleus:
        case CharacterBoneId::LeftIncus:
        case CharacterBoneId::LeftStapes:
        case CharacterBoneId::LeftIlium:
        case CharacterBoneId::LeftIschium:
        case CharacterBoneId::LeftPubis:
        case CharacterBoneId::LeftScaphoid:
        case CharacterBoneId::LeftLunate:
        case CharacterBoneId::LeftTriquetrum:
        case CharacterBoneId::LeftPisiform:
        case CharacterBoneId::LeftTrapezium:
        case CharacterBoneId::LeftTrapezoid:
        case CharacterBoneId::LeftCapitate:
        case CharacterBoneId::LeftHamate:
        case CharacterBoneId::LeftTalus:
        case CharacterBoneId::LeftCalcaneus:
        case CharacterBoneId::LeftNavicular:
        case CharacterBoneId::LeftCuboid:
        case CharacterBoneId::LeftMedialCuneiform:
        case CharacterBoneId::LeftIntermediateCuneiform:
        case CharacterBoneId::LeftLateralCuneiform:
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

bool characterBoneIsVertebra(CharacterBoneId bone) {
    const uint32_t v = static_cast<uint32_t>(bone);
    return (v >= static_cast<uint32_t>(CharacterBoneId::Cervical1) &&
            v <= static_cast<uint32_t>(CharacterBoneId::Cervical3)) ||
           (v >= static_cast<uint32_t>(CharacterBoneId::Thoracic1) &&
            v <= static_cast<uint32_t>(CharacterBoneId::Thoracic3)) ||
           (v >= static_cast<uint32_t>(CharacterBoneId::Lumbar1) &&
            v <= static_cast<uint32_t>(CharacterBoneId::Lumbar3)) ||
           bone == CharacterBoneId::Sacrum ||
           (v >= static_cast<uint32_t>(CharacterBoneId::Coccyx) &&
            v <= static_cast<uint32_t>(CharacterBoneId::Lumbar5));
}

bool characterBoneIsThoracicVertebra(CharacterBoneId bone) {
    const uint32_t v = static_cast<uint32_t>(bone);
    return (v >= static_cast<uint32_t>(CharacterBoneId::Thoracic1) &&
            v <= static_cast<uint32_t>(CharacterBoneId::Thoracic3)) ||
           (v >= static_cast<uint32_t>(CharacterBoneId::Thoracic4) &&
            v <= static_cast<uint32_t>(CharacterBoneId::Thoracic12));
}

bool characterBoneIsRib(CharacterBoneId bone) {
    const uint32_t v = static_cast<uint32_t>(bone);
    return v >= static_cast<uint32_t>(CharacterBoneId::LeftRib1) &&
           v <= static_cast<uint32_t>(CharacterBoneId::RightRib12);
}

int characterRibNumber(CharacterBoneId bone) {
    if (!characterBoneIsRib(bone)) return 0;
    const uint32_t v = static_cast<uint32_t>(bone);
    const uint32_t base = static_cast<uint32_t>(CharacterBoneId::LeftRib1);
    const uint32_t idx = (v - base) % 12u;
    return static_cast<int>(idx) + 1;
}

int characterRibSide(CharacterBoneId bone) {
    if (!characterBoneIsRib(bone)) return 0;
    const uint32_t v = static_cast<uint32_t>(bone);
    return v <= static_cast<uint32_t>(CharacterBoneId::LeftRib12) ? 1 : -1;
}

bool characterBoneIsTrueRib(CharacterBoneId bone) {
    const int n = characterRibNumber(bone);
    return n >= 1 && n <= 7;
}

bool characterBoneIsFalseRib(CharacterBoneId bone) {
    const int n = characterRibNumber(bone);
    return n >= 8 && n <= 10;
}

bool characterBoneIsFloatingRib(CharacterBoneId bone) {
    const int n = characterRibNumber(bone);
    return n >= 11 && n <= 12;
}

bool characterBoneIsThoracicCageBone(CharacterBoneId bone) {
    return characterBoneIsRib(bone) || bone == CharacterBoneId::Sternum ||
           bone == CharacterBoneId::LeftRibsUpper ||
           bone == CharacterBoneId::LeftRibsLower ||
           bone == CharacterBoneId::RightRibsUpper ||
           bone == CharacterBoneId::RightRibsLower;
}

bool characterBoneIsIlium(CharacterBoneId bone) {
    return bone == CharacterBoneId::LeftIlium ||
           bone == CharacterBoneId::RightIlium;
}

bool characterBoneIsIschium(CharacterBoneId bone) {
    return bone == CharacterBoneId::LeftIschium ||
           bone == CharacterBoneId::RightIschium;
}

bool characterBoneIsPubis(CharacterBoneId bone) {
    return bone == CharacterBoneId::LeftPubis ||
           bone == CharacterBoneId::RightPubis;
}

bool characterBoneIsHipBone(CharacterBoneId bone) {
    return characterBoneIsIlium(bone) || characterBoneIsIschium(bone) ||
           characterBoneIsPubis(bone);
}

bool characterBoneIsPelvicGirdleBone(CharacterBoneId bone) {
    return characterBoneIsHipBone(bone) || bone == CharacterBoneId::Pelvis;
}


bool characterBoneIsUpperLimbLongBone(CharacterBoneId bone) {
    return bone == CharacterBoneId::LeftHumerus ||
           bone == CharacterBoneId::RightHumerus ||
           bone == CharacterBoneId::LeftRadius ||
           bone == CharacterBoneId::RightRadius ||
           bone == CharacterBoneId::LeftUlna ||
           bone == CharacterBoneId::RightUlna;
}

bool characterBoneIsCarpal(CharacterBoneId bone) {
    return (bone >= CharacterBoneId::LeftScaphoid &&
            bone <= CharacterBoneId::LeftHamate) ||
           (bone >= CharacterBoneId::RightScaphoid &&
            bone <= CharacterBoneId::RightHamate);
}

bool characterBoneIsMetacarpal(CharacterBoneId bone) {
    return bone >= CharacterBoneId::LeftMetacarpal1 &&
           bone <= CharacterBoneId::RightMetacarpal5;
}

bool characterBoneIsPhalanx(CharacterBoneId bone) {
    return bone >= CharacterBoneId::LeftThumbProximal &&
           bone <= CharacterBoneId::RightLittleDistal &&
           characterBoneIsFinger(bone);
}

bool characterBoneIsThumbBone(CharacterBoneId bone) {
    return bone == CharacterBoneId::LeftThumbProximal ||
           bone == CharacterBoneId::LeftThumbDistal ||
           bone == CharacterBoneId::RightThumbProximal ||
           bone == CharacterBoneId::RightThumbDistal ||
           bone == CharacterBoneId::LeftMetacarpal1 ||
           bone == CharacterBoneId::RightMetacarpal1;
}

bool characterBoneIsUpperLimbBone(CharacterBoneId bone) {
    return characterBoneIsUpperLimbLongBone(bone) ||
           characterBoneIsCarpal(bone) || characterBoneIsMetacarpal(bone) ||
           characterBoneIsPhalanx(bone) ||
           bone == CharacterBoneId::LeftCarpals ||
           bone == CharacterBoneId::RightCarpals;
}


int characterHandDigit(CharacterBoneId bone) {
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
bool characterBoneIsFemur(CharacterBoneId bone) {
    return bone == CharacterBoneId::LeftFemur ||
           bone == CharacterBoneId::RightFemur;
}

bool characterBoneIsPatella(CharacterBoneId bone) {
    return bone == CharacterBoneId::LeftPatella ||
           bone == CharacterBoneId::RightPatella;
}

bool characterBoneIsTibia(CharacterBoneId bone) {
    return bone == CharacterBoneId::LeftTibia ||
           bone == CharacterBoneId::RightTibia;
}

bool characterBoneIsFibula(CharacterBoneId bone) {
    return bone == CharacterBoneId::LeftFibula ||
           bone == CharacterBoneId::RightFibula;
}

bool characterBoneIsTarsal(CharacterBoneId bone) {
    switch (bone) {
        case CharacterBoneId::LeftTalus:
        case CharacterBoneId::LeftCalcaneus:
        case CharacterBoneId::LeftNavicular:
        case CharacterBoneId::LeftCuboid:
        case CharacterBoneId::LeftMedialCuneiform:
        case CharacterBoneId::LeftIntermediateCuneiform:
        case CharacterBoneId::LeftLateralCuneiform:
        case CharacterBoneId::RightTalus:
        case CharacterBoneId::RightCalcaneus:
        case CharacterBoneId::RightNavicular:
        case CharacterBoneId::RightCuboid:
        case CharacterBoneId::RightMedialCuneiform:
        case CharacterBoneId::RightIntermediateCuneiform:
        case CharacterBoneId::RightLateralCuneiform:
            return true;
        default:
            return false;
    }
}

bool characterBoneIsMetatarsal(CharacterBoneId bone) {
    const uint32_t v = static_cast<uint32_t>(bone);
    return v >= static_cast<uint32_t>(CharacterBoneId::LeftMetatarsal1) &&
           v <= static_cast<uint32_t>(CharacterBoneId::RightMetatarsal5);
}

bool characterBoneIsFootPhalanx(CharacterBoneId bone) {
    return characterBoneIsToe(bone);
}

bool characterBoneIsHalluxBone(CharacterBoneId bone) {
    return bone == CharacterBoneId::LeftHalluxProximal ||
           bone == CharacterBoneId::LeftHalluxDistal ||
           bone == CharacterBoneId::RightHalluxProximal ||
           bone == CharacterBoneId::RightHalluxDistal;
}

bool characterBoneIsLowerLimbLongBone(CharacterBoneId bone) {
    return characterBoneIsFemur(bone) || characterBoneIsPatella(bone) ||
           characterBoneIsTibia(bone) || characterBoneIsFibula(bone);
}

bool characterBoneIsLowerLimbBone(CharacterBoneId bone) {
    return characterBoneIsLowerLimbLongBone(bone) ||
           characterBoneIsTarsal(bone) || characterBoneIsMetatarsal(bone) ||
           characterBoneIsFootPhalanx(bone);
}

int characterLowerLimbBoneSide(CharacterBoneId bone) {
    if (!characterBoneIsLowerLimbBone(bone)) return 0;
    if (characterBoneIsLeft(bone)) return 1;
    const auto r = [](CharacterBoneId b) {
        return b == CharacterBoneId::RightFemur ||
               b == CharacterBoneId::RightPatella ||
               b == CharacterBoneId::RightTibia ||
               b == CharacterBoneId::RightFibula ||
               (static_cast<uint32_t>(b) >=
                    static_cast<uint32_t>(CharacterBoneId::RightMetatarsal1) &&
                static_cast<uint32_t>(b) <=
                    static_cast<uint32_t>(CharacterBoneId::RightMetatarsal5)) ||
               (static_cast<uint32_t>(b) >=
                    static_cast<uint32_t>(CharacterBoneId::RightHalluxProximal) &&
                static_cast<uint32_t>(b) <=
                    static_cast<uint32_t>(CharacterBoneId::RightToe5Distal));
    };
    return r(bone) ? -1 : 0;
}

int characterFootDigit(CharacterBoneId bone) {
    switch (bone) {
        case CharacterBoneId::LeftMetatarsal1:
        case CharacterBoneId::RightMetatarsal1:
        case CharacterBoneId::LeftHalluxProximal:
        case CharacterBoneId::LeftHalluxDistal:
        case CharacterBoneId::RightHalluxProximal:
        case CharacterBoneId::RightHalluxDistal:
            return 0;
        case CharacterBoneId::LeftMetatarsal2:
        case CharacterBoneId::RightMetatarsal2:
        case CharacterBoneId::LeftToe2Proximal:
        case CharacterBoneId::LeftToe2Middle:
        case CharacterBoneId::LeftToe2Distal:
        case CharacterBoneId::RightToe2Proximal:
        case CharacterBoneId::RightToe2Middle:
        case CharacterBoneId::RightToe2Distal:
            return 1;
        case CharacterBoneId::LeftMetatarsal3:
        case CharacterBoneId::RightMetatarsal3:
        case CharacterBoneId::LeftToe3Proximal:
        case CharacterBoneId::LeftToe3Middle:
        case CharacterBoneId::LeftToe3Distal:
        case CharacterBoneId::RightToe3Proximal:
        case CharacterBoneId::RightToe3Middle:
        case CharacterBoneId::RightToe3Distal:
            return 2;
        case CharacterBoneId::LeftMetatarsal4:
        case CharacterBoneId::RightMetatarsal4:
        case CharacterBoneId::LeftToe4Proximal:
        case CharacterBoneId::LeftToe4Middle:
        case CharacterBoneId::LeftToe4Distal:
        case CharacterBoneId::RightToe4Proximal:
        case CharacterBoneId::RightToe4Middle:
        case CharacterBoneId::RightToe4Distal:
            return 3;
        case CharacterBoneId::LeftMetatarsal5:
        case CharacterBoneId::RightMetatarsal5:
        case CharacterBoneId::LeftToe5Proximal:
        case CharacterBoneId::LeftToe5Middle:
        case CharacterBoneId::LeftToe5Distal:
        case CharacterBoneId::RightToe5Proximal:
        case CharacterBoneId::RightToe5Middle:
        case CharacterBoneId::RightToe5Distal:
            return 4;
        default:
            return -1;
    }
}


int characterUpperLimbBoneSide(CharacterBoneId bone) {
    if (!characterBoneIsUpperLimbBone(bone)) return 0;
    switch (bone) {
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
        case CharacterBoneId::LeftScaphoid:
        case CharacterBoneId::LeftLunate:
        case CharacterBoneId::LeftTriquetrum:
        case CharacterBoneId::LeftPisiform:
        case CharacterBoneId::LeftTrapezium:
        case CharacterBoneId::LeftTrapezoid:
        case CharacterBoneId::LeftCapitate:
        case CharacterBoneId::LeftHamate:
            return 1;
        default:
            return -1;
    }
}

bool characterBoneIsClavicle(CharacterBoneId bone) {
    return bone == CharacterBoneId::LeftClavicle ||
           bone == CharacterBoneId::RightClavicle;
}

bool characterBoneIsScapula(CharacterBoneId bone) {
    return bone == CharacterBoneId::LeftScapula ||
           bone == CharacterBoneId::RightScapula;
}

bool characterBoneIsShoulderGirdleBone(CharacterBoneId bone) {
    return characterBoneIsClavicle(bone) || characterBoneIsScapula(bone);
}

int characterShoulderBoneSide(CharacterBoneId bone) {
    if (bone == CharacterBoneId::LeftClavicle ||
        bone == CharacterBoneId::LeftScapula)
        return 1;
    if (bone == CharacterBoneId::RightClavicle ||
        bone == CharacterBoneId::RightScapula)
        return -1;
    return 0;
}

int characterHipBoneSide(CharacterBoneId bone) {
    switch (bone) {
        case CharacterBoneId::LeftIlium:
        case CharacterBoneId::LeftIschium:
        case CharacterBoneId::LeftPubis:
            return 1;
        case CharacterBoneId::RightIlium:
        case CharacterBoneId::RightIschium:
        case CharacterBoneId::RightPubis:
            return -1;
        default:
            return 0;
    }
}
