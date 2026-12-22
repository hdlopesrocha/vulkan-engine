#include "src/core/character/CharacterRegion.hpp"

#include <cstring>

const char* characterRegionId(CharacterRegion region) {
    switch (region) {
        case CharacterRegion::Head: return "head";
        case CharacterRegion::Neck: return "neck";
        case CharacterRegion::Thorax: return "thorax";
        case CharacterRegion::Abdomen: return "abdomen";
        case CharacterRegion::Pelvis: return "pelvis";
        case CharacterRegion::LeftUpperArm: return "left-upper-arm";
        case CharacterRegion::LeftForearm: return "left-forearm";
        case CharacterRegion::LeftHand: return "left-hand";
        case CharacterRegion::RightUpperArm: return "right-upper-arm";
        case CharacterRegion::RightForearm: return "right-forearm";
        case CharacterRegion::RightHand: return "right-hand";
        case CharacterRegion::LeftThigh: return "left-thigh";
        case CharacterRegion::LeftLowerLeg: return "left-lower-leg";
        case CharacterRegion::LeftFoot: return "left-foot";
        case CharacterRegion::RightThigh: return "right-thigh";
        case CharacterRegion::RightLowerLeg: return "right-lower-leg";
        case CharacterRegion::RightFoot: return "right-foot";
        case CharacterRegion::Count: break;
    }
    return "unknown";
}

const char* characterRegionDisplayName(CharacterRegion region) {
    switch (region) {
        case CharacterRegion::Head: return "Head";
        case CharacterRegion::Neck: return "Neck";
        case CharacterRegion::Thorax: return "Thorax";
        case CharacterRegion::Abdomen: return "Abdomen";
        case CharacterRegion::Pelvis: return "Pelvis";
        case CharacterRegion::LeftUpperArm: return "Left Upper Arm";
        case CharacterRegion::LeftForearm: return "Left Forearm";
        case CharacterRegion::LeftHand: return "Left Hand";
        case CharacterRegion::RightUpperArm: return "Right Upper Arm";
        case CharacterRegion::RightForearm: return "Right Forearm";
        case CharacterRegion::RightHand: return "Right Hand";
        case CharacterRegion::LeftThigh: return "Left Thigh";
        case CharacterRegion::LeftLowerLeg: return "Left Lower Leg";
        case CharacterRegion::LeftFoot: return "Left Foot";
        case CharacterRegion::RightThigh: return "Right Thigh";
        case CharacterRegion::RightLowerLeg: return "Right Lower Leg";
        case CharacterRegion::RightFoot: return "Right Foot";
        case CharacterRegion::Count: break;
    }
    return "Unknown";
}

bool characterRegionFromId(const char* id, CharacterRegion& out) {
    if (!id) return false;
    for (size_t i = 0; i < kCharacterRegionCount; ++i) {
        const auto region = static_cast<CharacterRegion>(i);
        if (std::strcmp(id, characterRegionId(region)) == 0) {
            out = region;
            return true;
        }
    }
    return false;
}

CharacterBoneId characterRegionBone(CharacterRegion region) {
    switch (region) {
        case CharacterRegion::Head: return CharacterBoneId::Head;
        case CharacterRegion::Neck: return CharacterBoneId::Neck;
        case CharacterRegion::Thorax: return CharacterBoneId::Chest;
        case CharacterRegion::Abdomen: return CharacterBoneId::Spine;
        case CharacterRegion::Pelvis: return CharacterBoneId::Pelvis;
        case CharacterRegion::LeftUpperArm: return CharacterBoneId::LeftShoulder;
        case CharacterRegion::LeftForearm: return CharacterBoneId::LeftElbow;
        case CharacterRegion::LeftHand: return CharacterBoneId::LeftWrist;
        case CharacterRegion::RightUpperArm: return CharacterBoneId::RightShoulder;
        case CharacterRegion::RightForearm: return CharacterBoneId::RightElbow;
        case CharacterRegion::RightHand: return CharacterBoneId::RightWrist;
        case CharacterRegion::LeftThigh: return CharacterBoneId::LeftHip;
        case CharacterRegion::LeftLowerLeg: return CharacterBoneId::LeftKnee;
        case CharacterRegion::LeftFoot: return CharacterBoneId::LeftAnkle;
        case CharacterRegion::RightThigh: return CharacterBoneId::RightHip;
        case CharacterRegion::RightLowerLeg: return CharacterBoneId::RightKnee;
        case CharacterRegion::RightFoot: return CharacterBoneId::RightAnkle;
        case CharacterRegion::Count: break;
    }
    return CharacterBoneId::Root;
}

bool characterRegionIsLeft(CharacterRegion region) {
    switch (region) {
        case CharacterRegion::LeftUpperArm:
        case CharacterRegion::LeftForearm:
        case CharacterRegion::LeftHand:
        case CharacterRegion::LeftThigh:
        case CharacterRegion::LeftLowerLeg:
        case CharacterRegion::LeftFoot:
            return true;
        default:
            return false;
    }
}
