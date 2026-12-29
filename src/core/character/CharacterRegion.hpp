#pragma once

#include <cstddef>
#include <cstdint>

#include "src/core/character/CharacterBoneId.hpp"

// Independently editable anatomical regions. Multiple regions may share one
// geometry template while keeping distinct semantic ids and transforms.
// Values 0..16 are the original vertical-slice regions and remain stable;
// granular face/hand-digit/foot-toe regions append after them.
enum class CharacterRegion : uint32_t {
    Head = 0,
    Neck,
    Thorax,
    Abdomen,
    Pelvis,
    LeftUpperArm,
    LeftForearm,
    LeftHand,
    RightUpperArm,
    RightForearm,
    RightHand,
    LeftThigh,
    LeftLowerLeg,
    LeftFoot,
    RightThigh,
    RightLowerLeg,
    RightFoot,
    Face,
    LeftEye,
    RightEye,
    LeftEar,
    RightEar,
    Mouth,
    Nose,
    LeftThumb,
    LeftIndexFinger,
    LeftMiddleFinger,
    LeftRingFinger,
    LeftLittleFinger,
    RightThumb,
    RightIndexFinger,
    RightMiddleFinger,
    RightRingFinger,
    RightLittleFinger,
    LeftFootToes,
    RightFootToes,
    Count
};

inline constexpr size_t kCharacterRegionCount =
    static_cast<size_t>(CharacterRegion::Count);
inline constexpr size_t kCharacterLegacyRegionCount = 17;
inline constexpr uint64_t kAllCharacterRegionsMask =
    (uint64_t{1} << kCharacterRegionCount) - uint64_t{1};

inline constexpr uint64_t characterRegionBit(CharacterRegion region) {
    return uint64_t{1} << static_cast<uint32_t>(region);
}

const char* characterRegionId(CharacterRegion region);
const char* characterRegionDisplayName(CharacterRegion region);
bool characterRegionFromId(const char* id, CharacterRegion& out);
CharacterBoneId characterRegionBone(CharacterRegion region);
// Deterministic region assignment for every stable bone identifier.
CharacterRegion characterRegionForBone(CharacterBoneId bone);
bool characterRegionIsLeft(CharacterRegion region);
bool characterRegionIsFacial(CharacterRegion region);
bool characterRegionIsHandDigit(CharacterRegion region);
bool characterRegionIsFootToes(CharacterRegion region);
