#include "src/core/character/CharacterRegion.hpp"

#include <cstring>

namespace {

struct RegionEntry {
    const char* id;
    const char* displayName;
    CharacterBoneId bone;
    bool left;
};

// Order must match CharacterRegion exactly.
const RegionEntry kRegions[] = {
    {"head", "Head", CharacterBoneId::Head, false},
    {"neck", "Neck", CharacterBoneId::Neck, false},
    {"thorax", "Thorax", CharacterBoneId::Chest, false},
    {"abdomen", "Abdomen", CharacterBoneId::Spine, false},
    {"pelvis", "Pelvis", CharacterBoneId::Pelvis, false},
    {"left-upper-arm", "Left Upper Arm", CharacterBoneId::LeftShoulder, true},
    {"left-forearm", "Left Forearm", CharacterBoneId::LeftElbow, true},
    {"left-hand", "Left Hand", CharacterBoneId::LeftWrist, true},
    {"right-upper-arm", "Right Upper Arm", CharacterBoneId::RightShoulder, false},
    {"right-forearm", "Right Forearm", CharacterBoneId::RightElbow, false},
    {"right-hand", "Right Hand", CharacterBoneId::RightWrist, false},
    {"left-thigh", "Left Thigh", CharacterBoneId::LeftHip, true},
    {"left-lower-leg", "Left Lower Leg", CharacterBoneId::LeftKnee, true},
    {"left-foot", "Left Foot", CharacterBoneId::LeftAnkle, true},
    {"right-thigh", "Right Thigh", CharacterBoneId::RightHip, false},
    {"right-lower-leg", "Right Lower Leg", CharacterBoneId::RightKnee, false},
    {"right-foot", "Right Foot", CharacterBoneId::RightAnkle, false},
    {"face", "Face", CharacterBoneId::Head, false},
    {"left-eye", "Left Eye", CharacterBoneId::Head, true},
    {"right-eye", "Right Eye", CharacterBoneId::Head, false},
    {"left-ear", "Left Ear", CharacterBoneId::Head, true},
    {"right-ear", "Right Ear", CharacterBoneId::Head, false},
    {"mouth", "Mouth", CharacterBoneId::Head, false},
    {"nose", "Nose", CharacterBoneId::Head, false},
    {"left-thumb", "Left Thumb", CharacterBoneId::LeftWrist, true},
    {"left-index-finger", "Left Index Finger", CharacterBoneId::LeftWrist, true},
    {"left-middle-finger", "Left Middle Finger", CharacterBoneId::LeftWrist, true},
    {"left-ring-finger", "Left Ring Finger", CharacterBoneId::LeftWrist, true},
    {"left-little-finger", "Left Little Finger", CharacterBoneId::LeftWrist, true},
    {"right-thumb", "Right Thumb", CharacterBoneId::RightWrist, false},
    {"right-index-finger", "Right Index Finger", CharacterBoneId::RightWrist, false},
    {"right-middle-finger", "Right Middle Finger", CharacterBoneId::RightWrist, false},
    {"right-ring-finger", "Right Ring Finger", CharacterBoneId::RightWrist, false},
    {"right-little-finger", "Right Little Finger", CharacterBoneId::RightWrist, false},
    {"left-foot-toes", "Left Foot Toes", CharacterBoneId::LeftAnkle, true},
    {"right-foot-toes", "Right Foot Toes", CharacterBoneId::RightAnkle, false},
};

static_assert(sizeof(kRegions) / sizeof(kRegions[0]) == kCharacterRegionCount,
              "Region table must cover every CharacterRegion");

}  // namespace

const char* characterRegionId(CharacterRegion region) {
    const size_t index = static_cast<size_t>(region);
    if (index >= kCharacterRegionCount) return "unknown";
    return kRegions[index].id;
}

const char* characterRegionDisplayName(CharacterRegion region) {
    const size_t index = static_cast<size_t>(region);
    if (index >= kCharacterRegionCount) return "Unknown";
    return kRegions[index].displayName;
}

bool characterRegionFromId(const char* id, CharacterRegion& out) {
    if (!id) return false;
    for (size_t i = 0; i < kCharacterRegionCount; ++i) {
        if (std::strcmp(id, kRegions[i].id) == 0) {
            out = static_cast<CharacterRegion>(i);
            return true;
        }
    }
    return false;
}

CharacterBoneId characterRegionBone(CharacterRegion region) {
    const size_t index = static_cast<size_t>(region);
    if (index >= kCharacterRegionCount) return CharacterBoneId::Root;
    return kRegions[index].bone;
}


CharacterRegion characterRegionForBone(CharacterBoneId bone) {
    switch (bone) {
        case CharacterBoneId::Root:
            return CharacterRegion::Pelvis;
        case CharacterBoneId::Skull:
        case CharacterBoneId::Frontal:
        case CharacterBoneId::LeftParietal:
        case CharacterBoneId::RightParietal:
        case CharacterBoneId::Occipital:
        case CharacterBoneId::LeftTemporal:
        case CharacterBoneId::RightTemporal:
        case CharacterBoneId::Sphenoid:
        case CharacterBoneId::Ethmoid:
        case CharacterBoneId::LeftMalleus:
        case CharacterBoneId::LeftIncus:
        case CharacterBoneId::LeftStapes:
        case CharacterBoneId::RightMalleus:
        case CharacterBoneId::RightIncus:
        case CharacterBoneId::RightStapes:
        case CharacterBoneId::Cervical1:
        case CharacterBoneId::Cervical2:
        case CharacterBoneId::Cervical3:
        case CharacterBoneId::Cervical4:
        case CharacterBoneId::Cervical5:
        case CharacterBoneId::Cervical6:
        case CharacterBoneId::Cervical7:
            return CharacterRegion::Head;
        case CharacterBoneId::Mandible:
        case CharacterBoneId::LeftMaxilla:
        case CharacterBoneId::RightMaxilla:
            return CharacterRegion::Mouth;
        case CharacterBoneId::LeftZygomatic:
        case CharacterBoneId::RightZygomatic:
        case CharacterBoneId::LeftNasal:
        case CharacterBoneId::RightNasal:
        case CharacterBoneId::LeftLacrimal:
        case CharacterBoneId::RightLacrimal:
        case CharacterBoneId::LeftPalatine:
        case CharacterBoneId::RightPalatine:
        case CharacterBoneId::LeftInferiorNasalConcha:
        case CharacterBoneId::RightInferiorNasalConcha:
        case CharacterBoneId::Vomer:
            return CharacterRegion::Face;
        case CharacterBoneId::Neck:
        case CharacterBoneId::Hyoid:
            return CharacterRegion::Neck;
        case CharacterBoneId::Chest:
        case CharacterBoneId::Thoracic1:
        case CharacterBoneId::Thoracic2:
        case CharacterBoneId::Thoracic3:
        case CharacterBoneId::Thoracic4:
        case CharacterBoneId::Thoracic5:
        case CharacterBoneId::Thoracic6:
        case CharacterBoneId::Thoracic7:
        case CharacterBoneId::Thoracic8:
        case CharacterBoneId::Thoracic9:
        case CharacterBoneId::Thoracic10:
        case CharacterBoneId::Thoracic11:
        case CharacterBoneId::Thoracic12:
        case CharacterBoneId::LeftClavicle:
        case CharacterBoneId::RightClavicle:
        case CharacterBoneId::LeftScapula:
        case CharacterBoneId::RightScapula:
        case CharacterBoneId::LeftRibsUpper:
        case CharacterBoneId::LeftRibsLower:
        case CharacterBoneId::RightRibsUpper:
        case CharacterBoneId::RightRibsLower:
        case CharacterBoneId::Sternum:
            return CharacterRegion::Thorax;
        case CharacterBoneId::Spine:
        case CharacterBoneId::Lumbar1:
        case CharacterBoneId::Lumbar2:
        case CharacterBoneId::Lumbar3:
        case CharacterBoneId::Lumbar4:
        case CharacterBoneId::Lumbar5:
            return CharacterRegion::Abdomen;
        case CharacterBoneId::Pelvis:
        case CharacterBoneId::Sacrum:
        case CharacterBoneId::Coccyx:
        case CharacterBoneId::LeftIlium:
        case CharacterBoneId::RightIlium:
        case CharacterBoneId::LeftIschium:
        case CharacterBoneId::RightIschium:
        case CharacterBoneId::LeftPubis:
        case CharacterBoneId::RightPubis:
            return CharacterRegion::Pelvis;
        case CharacterBoneId::LeftShoulder:
        case CharacterBoneId::LeftHumerus:
            return CharacterRegion::LeftUpperArm;
        case CharacterBoneId::LeftElbow:
        case CharacterBoneId::LeftRadius:
        case CharacterBoneId::LeftUlna:
            return CharacterRegion::LeftForearm;
        case CharacterBoneId::RightShoulder:
        case CharacterBoneId::RightHumerus:
            return CharacterRegion::RightUpperArm;
        case CharacterBoneId::RightElbow:
        case CharacterBoneId::RightRadius:
        case CharacterBoneId::RightUlna:
            return CharacterRegion::RightForearm;
        case CharacterBoneId::LeftHip:
        case CharacterBoneId::LeftFemur:
            return CharacterRegion::LeftThigh;
        case CharacterBoneId::LeftKnee:
        case CharacterBoneId::LeftPatella:
        case CharacterBoneId::LeftTibia:
        case CharacterBoneId::LeftFibula:
            return CharacterRegion::LeftLowerLeg;
        case CharacterBoneId::RightHip:
        case CharacterBoneId::RightFemur:
            return CharacterRegion::RightThigh;
        case CharacterBoneId::RightKnee:
        case CharacterBoneId::RightPatella:
        case CharacterBoneId::RightTibia:
        case CharacterBoneId::RightFibula:
            return CharacterRegion::RightLowerLeg;
        case CharacterBoneId::LeftAnkle:
        case CharacterBoneId::LeftTarsals:
        case CharacterBoneId::LeftTalus:
        case CharacterBoneId::LeftCalcaneus:
        case CharacterBoneId::LeftNavicular:
        case CharacterBoneId::LeftCuboid:
        case CharacterBoneId::LeftMedialCuneiform:
        case CharacterBoneId::LeftIntermediateCuneiform:
        case CharacterBoneId::LeftLateralCuneiform:
            return CharacterRegion::LeftFoot;
        case CharacterBoneId::RightAnkle:
        case CharacterBoneId::RightTarsals:
        case CharacterBoneId::RightTalus:
        case CharacterBoneId::RightCalcaneus:
        case CharacterBoneId::RightNavicular:
        case CharacterBoneId::RightCuboid:
        case CharacterBoneId::RightMedialCuneiform:
        case CharacterBoneId::RightIntermediateCuneiform:
        case CharacterBoneId::RightLateralCuneiform:
            return CharacterRegion::RightFoot;
        case CharacterBoneId::LeftCarpals:
        case CharacterBoneId::LeftScaphoid:
        case CharacterBoneId::LeftLunate:
        case CharacterBoneId::LeftTriquetrum:
        case CharacterBoneId::LeftPisiform:
        case CharacterBoneId::LeftTrapezium:
        case CharacterBoneId::LeftTrapezoid:
        case CharacterBoneId::LeftCapitate:
        case CharacterBoneId::LeftHamate:
            return CharacterRegion::LeftHand;
        case CharacterBoneId::RightCarpals:
        case CharacterBoneId::RightScaphoid:
        case CharacterBoneId::RightLunate:
        case CharacterBoneId::RightTriquetrum:
        case CharacterBoneId::RightPisiform:
        case CharacterBoneId::RightTrapezium:
        case CharacterBoneId::RightTrapezoid:
        case CharacterBoneId::RightCapitate:
        case CharacterBoneId::RightHamate:
            return CharacterRegion::RightHand;
        default: break;
    }
    // Ribs by numeric level.
    const uint32_t ribLeft = static_cast<uint32_t>(CharacterBoneId::LeftRib1);
    const uint32_t ribLeftEnd = static_cast<uint32_t>(CharacterBoneId::LeftRib12);
    const uint32_t ribRight = static_cast<uint32_t>(CharacterBoneId::RightRib1);
    const uint32_t v = static_cast<uint32_t>(bone);
    if (v >= ribLeft && v <= ribLeftEnd) return CharacterRegion::Thorax;
    if (v >= ribRight && v <= ribRight + 11u) return CharacterRegion::Thorax;
    switch (bone) {
        case CharacterBoneId::LeftMetacarpal1: return CharacterRegion::LeftThumb;
        case CharacterBoneId::LeftMetacarpal2: return CharacterRegion::LeftIndexFinger;
        case CharacterBoneId::LeftMetacarpal3: return CharacterRegion::LeftMiddleFinger;
        case CharacterBoneId::LeftMetacarpal4: return CharacterRegion::LeftRingFinger;
        case CharacterBoneId::LeftMetacarpal5: return CharacterRegion::LeftLittleFinger;
        case CharacterBoneId::RightMetacarpal1: return CharacterRegion::RightThumb;
        case CharacterBoneId::RightMetacarpal2: return CharacterRegion::RightIndexFinger;
        case CharacterBoneId::RightMetacarpal3: return CharacterRegion::RightMiddleFinger;
        case CharacterBoneId::RightMetacarpal4: return CharacterRegion::RightRingFinger;
        case CharacterBoneId::RightMetacarpal5: return CharacterRegion::RightLittleFinger;
        case CharacterBoneId::LeftMetatarsal1:
        case CharacterBoneId::LeftMetatarsal2:
        case CharacterBoneId::LeftMetatarsal3:
        case CharacterBoneId::LeftMetatarsal4:
        case CharacterBoneId::LeftMetatarsal5:
            return CharacterRegion::LeftFootToes;
        case CharacterBoneId::RightMetatarsal1:
        case CharacterBoneId::RightMetatarsal2:
        case CharacterBoneId::RightMetatarsal3:
        case CharacterBoneId::RightMetatarsal4:
        case CharacterBoneId::RightMetatarsal5:
            return CharacterRegion::RightFootToes;
        default: break;
    }
    if (characterBoneIsToe(bone))
        return characterBoneIsLeft(bone) ? CharacterRegion::LeftFootToes
                                         : CharacterRegion::RightFootToes;
    if (characterBoneIsFinger(bone)) {
        const uint32_t fv = static_cast<uint32_t>(bone);
        const uint32_t thumbD = static_cast<uint32_t>(CharacterBoneId::LeftThumbDistal);
        const uint32_t idxD = static_cast<uint32_t>(CharacterBoneId::LeftIndexDistal);
        const uint32_t midD = static_cast<uint32_t>(CharacterBoneId::LeftMiddleDistal);
        const uint32_t ringD = static_cast<uint32_t>(CharacterBoneId::LeftRingDistal);
        const uint32_t thumbR = static_cast<uint32_t>(CharacterBoneId::RightThumbProximal);
        const uint32_t thumbRD = static_cast<uint32_t>(CharacterBoneId::RightThumbDistal);
        const uint32_t idxRD = static_cast<uint32_t>(CharacterBoneId::RightIndexDistal);
        const uint32_t midRD = static_cast<uint32_t>(CharacterBoneId::RightMiddleDistal);
        const uint32_t ringRD = static_cast<uint32_t>(CharacterBoneId::RightRingDistal);
        if (fv <= thumbD) return CharacterRegion::LeftThumb;
        if (fv <= idxD) return CharacterRegion::LeftIndexFinger;
        if (fv <= midD) return CharacterRegion::LeftMiddleFinger;
        if (fv <= ringD) return CharacterRegion::LeftRingFinger;
        if (fv < thumbR) return CharacterRegion::LeftLittleFinger;
        if (fv <= thumbRD) return CharacterRegion::RightThumb;
        if (fv <= idxRD) return CharacterRegion::RightIndexFinger;
        if (fv <= midRD) return CharacterRegion::RightMiddleFinger;
        if (fv <= ringRD) return CharacterRegion::RightRingFinger;
        return CharacterRegion::RightLittleFinger;
    }
    return characterBoneIsLeft(bone) ? CharacterRegion::LeftHand
                                     : CharacterRegion::RightHand;
}

bool characterRegionIsLeft(CharacterRegion region) {
    const size_t index = static_cast<size_t>(region);
    if (index >= kCharacterRegionCount) return false;
    return kRegions[index].left;
}

bool characterRegionIsFacial(CharacterRegion region) {
    switch (region) {
        case CharacterRegion::Face:
        case CharacterRegion::LeftEye:
        case CharacterRegion::RightEye:
        case CharacterRegion::LeftEar:
        case CharacterRegion::RightEar:
        case CharacterRegion::Mouth:
        case CharacterRegion::Nose:
            return true;
        default:
            return false;
    }
}

bool characterRegionIsHandDigit(CharacterRegion region) {
    const uint32_t value = static_cast<uint32_t>(region);
    return value >= static_cast<uint32_t>(CharacterRegion::LeftThumb) &&
           value <= static_cast<uint32_t>(CharacterRegion::RightLittleFinger);
}

bool characterRegionIsFootToes(CharacterRegion region) {
    return region == CharacterRegion::LeftFootToes ||
           region == CharacterRegion::RightFootToes;
}
