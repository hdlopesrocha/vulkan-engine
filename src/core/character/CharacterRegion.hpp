#pragma once

#include <cstddef>
#include <cstdint>

#include "src/core/character/CharacterBoneId.hpp"

// Independently editable anatomical regions. Multiple regions may share one
// geometry template while keeping distinct semantic ids and transforms.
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
    Count
};

inline constexpr size_t kCharacterRegionCount =
    static_cast<size_t>(CharacterRegion::Count);

const char* characterRegionId(CharacterRegion region);
const char* characterRegionDisplayName(CharacterRegion region);
bool characterRegionFromId(const char* id, CharacterRegion& out);
CharacterBoneId characterRegionBone(CharacterRegion region);
bool characterRegionIsLeft(CharacterRegion region);
