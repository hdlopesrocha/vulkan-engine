#pragma once

#include <cstddef>
#include <cstdint>

// Stable semantic skeletal bone identifiers. Array positions are runtime
// details; these enum values and their string keys are the persistent names.
// Values 0..17 are the original vertical-slice skeleton and must never be
// renumbered; anatomical detail bones append after them.
enum class CharacterBoneId : uint32_t {
    Root = 0,
    Pelvis,
    Spine,
    Chest,
    Neck,
    Head,
    LeftShoulder,
    LeftElbow,
    LeftWrist,
    RightShoulder,
    RightElbow,
    RightWrist,
    LeftHip,
    LeftKnee,
    LeftAnkle,
    RightHip,
    RightKnee,
    RightAnkle,
    // Axial detail.
    Skull,
    Mandible,
    Sacrum,
    Cervical1,
    Cervical2,
    Cervical3,
    Thoracic1,
    Thoracic2,
    Thoracic3,
    Lumbar1,
    Lumbar2,
    Lumbar3,
    LeftRibsUpper,
    LeftRibsLower,
    RightRibsUpper,
    RightRibsLower,
    Sternum,
    // Shoulder girdle and arm detail.
    LeftClavicle,
    RightClavicle,
    LeftScapula,
    RightScapula,
    LeftHumerus,
    RightHumerus,
    LeftRadius,
    RightRadius,
    LeftUlna,
    RightUlna,
    // Hand detail.
    LeftCarpals,
    RightCarpals,
    LeftMetacarpal1,
    LeftMetacarpal2,
    LeftMetacarpal3,
    LeftMetacarpal4,
    LeftMetacarpal5,
    RightMetacarpal1,
    RightMetacarpal2,
    RightMetacarpal3,
    RightMetacarpal4,
    RightMetacarpal5,
    LeftThumbProximal,
    LeftThumbDistal,
    RightThumbProximal,
    RightThumbDistal,
    LeftIndexProximal,
    LeftIndexMiddle,
    LeftIndexDistal,
    RightIndexProximal,
    RightIndexMiddle,
    RightIndexDistal,
    LeftMiddleProximal,
    LeftMiddleMiddle,
    LeftMiddleDistal,
    RightMiddleProximal,
    RightMiddleMiddle,
    RightMiddleDistal,
    LeftRingProximal,
    LeftRingMiddle,
    LeftRingDistal,
    RightRingProximal,
    RightRingMiddle,
    RightRingDistal,
    LeftLittleProximal,
    LeftLittleMiddle,
    LeftLittleDistal,
    RightLittleProximal,
    RightLittleMiddle,
    RightLittleDistal,
    // Leg detail.
    LeftFemur,
    RightFemur,
    LeftPatella,
    RightPatella,
    LeftTibia,
    RightTibia,
    LeftFibula,
    RightFibula,
    LeftTarsals,
    RightTarsals,
    LeftMetatarsal1,
    LeftMetatarsal2,
    LeftMetatarsal3,
    LeftMetatarsal4,
    LeftMetatarsal5,
    RightMetatarsal1,
    RightMetatarsal2,
    RightMetatarsal3,
    RightMetatarsal4,
    RightMetatarsal5,
    LeftHalluxProximal,
    LeftHalluxDistal,
    RightHalluxProximal,
    RightHalluxDistal,
    LeftToe2Proximal,
    LeftToe2Middle,
    LeftToe2Distal,
    RightToe2Proximal,
    RightToe2Middle,
    RightToe2Distal,
    LeftToe3Proximal,
    LeftToe3Middle,
    LeftToe3Distal,
    RightToe3Proximal,
    RightToe3Middle,
    RightToe3Distal,
    LeftToe4Proximal,
    LeftToe4Middle,
    LeftToe4Distal,
    RightToe4Proximal,
    RightToe4Middle,
    RightToe4Distal,
    LeftToe5Proximal,
    LeftToe5Middle,
    LeftToe5Distal,
    RightToe5Proximal,
    RightToe5Middle,
    RightToe5Distal,
    // Complete adult axial skeleton, individual ribs, craniofacial bones,
    // auditory ossicles, fused hip-bone components and individual carpals/
    // tarsals. Existing values above are never renumbered.
    Coccyx,
    Cervical4,
    Cervical5,
    Cervical6,
    Cervical7,
    Thoracic4,
    Thoracic5,
    Thoracic6,
    Thoracic7,
    Thoracic8,
    Thoracic9,
    Thoracic10,
    Thoracic11,
    Thoracic12,
    Lumbar4,
    Lumbar5,
    LeftRib1,
    LeftRib2,
    LeftRib3,
    LeftRib4,
    LeftRib5,
    LeftRib6,
    LeftRib7,
    LeftRib8,
    LeftRib9,
    LeftRib10,
    LeftRib11,
    LeftRib12,
    RightRib1,
    RightRib2,
    RightRib3,
    RightRib4,
    RightRib5,
    RightRib6,
    RightRib7,
    RightRib8,
    RightRib9,
    RightRib10,
    RightRib11,
    RightRib12,
    Frontal,
    LeftParietal,
    RightParietal,
    Occipital,
    LeftTemporal,
    RightTemporal,
    Sphenoid,
    Ethmoid,
    LeftZygomatic,
    RightZygomatic,
    LeftMaxilla,
    RightMaxilla,
    LeftNasal,
    RightNasal,
    LeftLacrimal,
    RightLacrimal,
    LeftPalatine,
    RightPalatine,
    LeftInferiorNasalConcha,
    RightInferiorNasalConcha,
    Vomer,
    Hyoid,
    LeftMalleus,
    LeftIncus,
    LeftStapes,
    RightMalleus,
    RightIncus,
    RightStapes,
    LeftIlium,
    RightIlium,
    LeftIschium,
    RightIschium,
    LeftPubis,
    RightPubis,
    LeftScaphoid,
    LeftLunate,
    LeftTriquetrum,
    LeftPisiform,
    LeftTrapezium,
    LeftTrapezoid,
    LeftCapitate,
    LeftHamate,
    RightScaphoid,
    RightLunate,
    RightTriquetrum,
    RightPisiform,
    RightTrapezium,
    RightTrapezoid,
    RightCapitate,
    RightHamate,
    LeftTalus,
    LeftCalcaneus,
    LeftNavicular,
    LeftCuboid,
    LeftMedialCuneiform,
    LeftIntermediateCuneiform,
    LeftLateralCuneiform,
    RightTalus,
    RightCalcaneus,
    RightNavicular,
    RightCuboid,
    RightMedialCuneiform,
    RightIntermediateCuneiform,
    RightLateralCuneiform,
    Count
};

inline constexpr size_t kCharacterBoneCount =
    static_cast<size_t>(CharacterBoneId::Count);

// Original 18-bone vertical-slice subset preserved for compatibility checks.
inline constexpr size_t kCharacterLegacyBoneCount = 18;

const char* characterBoneKey(CharacterBoneId bone);
const char* characterBoneDisplayName(CharacterBoneId bone);
bool characterBoneFromKey(const char* key, CharacterBoneId& out);
bool characterBoneIsLeft(CharacterBoneId bone);
bool characterBoneIsFinger(CharacterBoneId bone);
bool characterBoneIsToe(CharacterBoneId bone);
bool characterBoneIsVertebra(CharacterBoneId bone);
bool characterBoneIsThoracicVertebra(CharacterBoneId bone);
bool characterBoneIsRib(CharacterBoneId bone);
bool characterBoneIsTrueRib(CharacterBoneId bone);
bool characterBoneIsFalseRib(CharacterBoneId bone);
bool characterBoneIsFloatingRib(CharacterBoneId bone);
bool characterBoneIsThoracicCageBone(CharacterBoneId bone);
bool characterBoneIsIlium(CharacterBoneId bone);
bool characterBoneIsIschium(CharacterBoneId bone);
bool characterBoneIsPubis(CharacterBoneId bone);
bool characterBoneIsHipBone(CharacterBoneId bone);
bool characterBoneIsPelvicGirdleBone(CharacterBoneId bone);
bool characterBoneIsUpperLimbLongBone(CharacterBoneId bone);
bool characterBoneIsCarpal(CharacterBoneId bone);
bool characterBoneIsMetacarpal(CharacterBoneId bone);
bool characterBoneIsPhalanx(CharacterBoneId bone);
bool characterBoneIsThumbBone(CharacterBoneId bone);
bool characterBoneIsUpperLimbBone(CharacterBoneId bone);
int characterUpperLimbBoneSide(CharacterBoneId bone); // +1 left, -1 right, 0
int characterHandDigit(CharacterBoneId bone); // 0 thumb, 1 index, 2 middle, 3 ring, 4 little, -1 otherwise
bool characterBoneIsFemur(CharacterBoneId bone);
bool characterBoneIsPatella(CharacterBoneId bone);
bool characterBoneIsTibia(CharacterBoneId bone);
bool characterBoneIsFibula(CharacterBoneId bone);
bool characterBoneIsTarsal(CharacterBoneId bone);
bool characterBoneIsMetatarsal(CharacterBoneId bone);
bool characterBoneIsFootPhalanx(CharacterBoneId bone);
bool characterBoneIsHalluxBone(CharacterBoneId bone);
bool characterBoneIsLowerLimbLongBone(CharacterBoneId bone);
bool characterBoneIsLowerLimbBone(CharacterBoneId bone);
int characterLowerLimbBoneSide(CharacterBoneId bone); // +1 left, -1 right, 0 otherwise
int characterFootDigit(CharacterBoneId bone); // 0 hallux, 1..4 lesser toes, -1 otherwise
bool characterBoneIsClavicle(CharacterBoneId bone);
bool characterBoneIsScapula(CharacterBoneId bone);
bool characterBoneIsShoulderGirdleBone(CharacterBoneId bone);
int characterShoulderBoneSide(CharacterBoneId bone); // +1 left, -1 right, 0
int characterHipBoneSide(CharacterBoneId bone); // +1 left, -1 right, 0 otherwise
int characterRibNumber(CharacterBoneId bone); // 1..12, 0 if not a rib
int characterRibSide(CharacterBoneId bone);   // +1 left, -1 right, 0 otherwise
