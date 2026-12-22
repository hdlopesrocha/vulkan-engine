#include "src/core/character/CharacterBoneId.hpp"

#include <cstring>

const char* characterBoneKey(CharacterBoneId bone) {
    switch (bone) {
        case CharacterBoneId::Root: return "skeleton.root";
        case CharacterBoneId::Pelvis: return "skeleton.pelvis";
        case CharacterBoneId::Spine: return "skeleton.spine";
        case CharacterBoneId::Chest: return "skeleton.chest";
        case CharacterBoneId::Neck: return "skeleton.neck";
        case CharacterBoneId::Head: return "skeleton.head";
        case CharacterBoneId::LeftShoulder: return "skeleton.arm.left.shoulder";
        case CharacterBoneId::LeftElbow: return "skeleton.arm.left.elbow";
        case CharacterBoneId::LeftWrist: return "skeleton.arm.left.wrist";
        case CharacterBoneId::RightShoulder: return "skeleton.arm.right.shoulder";
        case CharacterBoneId::RightElbow: return "skeleton.arm.right.elbow";
        case CharacterBoneId::RightWrist: return "skeleton.arm.right.wrist";
        case CharacterBoneId::LeftHip: return "skeleton.leg.left.hip";
        case CharacterBoneId::LeftKnee: return "skeleton.leg.left.knee";
        case CharacterBoneId::LeftAnkle: return "skeleton.leg.left.ankle";
        case CharacterBoneId::RightHip: return "skeleton.leg.right.hip";
        case CharacterBoneId::RightKnee: return "skeleton.leg.right.knee";
        case CharacterBoneId::RightAnkle: return "skeleton.leg.right.ankle";
        case CharacterBoneId::Count: break;
    }
    return "skeleton.unknown";
}

const char* characterBoneDisplayName(CharacterBoneId bone) {
    switch (bone) {
        case CharacterBoneId::Root: return "Root";
        case CharacterBoneId::Pelvis: return "Pelvis";
        case CharacterBoneId::Spine: return "Spine";
        case CharacterBoneId::Chest: return "Chest";
        case CharacterBoneId::Neck: return "Neck";
        case CharacterBoneId::Head: return "Head";
        case CharacterBoneId::LeftShoulder: return "Left Shoulder";
        case CharacterBoneId::LeftElbow: return "Left Elbow";
        case CharacterBoneId::LeftWrist: return "Left Wrist";
        case CharacterBoneId::RightShoulder: return "Right Shoulder";
        case CharacterBoneId::RightElbow: return "Right Elbow";
        case CharacterBoneId::RightWrist: return "Right Wrist";
        case CharacterBoneId::LeftHip: return "Left Hip";
        case CharacterBoneId::LeftKnee: return "Left Knee";
        case CharacterBoneId::LeftAnkle: return "Left Ankle";
        case CharacterBoneId::RightHip: return "Right Hip";
        case CharacterBoneId::RightKnee: return "Right Knee";
        case CharacterBoneId::RightAnkle: return "Right Ankle";
        case CharacterBoneId::Count: break;
    }
    return "Unknown";
}

bool characterBoneFromKey(const char* key, CharacterBoneId& out) {
    if (!key) return false;
    for (size_t i = 0; i < kCharacterBoneCount; ++i) {
        const auto bone = static_cast<CharacterBoneId>(i);
        if (std::strcmp(key, characterBoneKey(bone)) == 0) {
            out = bone;
            return true;
        }
    }
    return false;
}
