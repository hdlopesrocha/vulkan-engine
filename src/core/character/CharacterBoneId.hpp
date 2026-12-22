#pragma once

#include <cstddef>
#include <cstdint>

// Stable semantic skeletal bone identifiers. Array positions are runtime
// details; these enum values and their string keys are the persistent names.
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
    Count
};

inline constexpr size_t kCharacterBoneCount =
    static_cast<size_t>(CharacterBoneId::Count);

const char* characterBoneKey(CharacterBoneId bone);
const char* characterBoneDisplayName(CharacterBoneId bone);
bool characterBoneFromKey(const char* key, CharacterBoneId& out);
