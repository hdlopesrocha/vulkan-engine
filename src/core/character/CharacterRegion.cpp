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
