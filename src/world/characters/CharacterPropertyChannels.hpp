#pragma once

#include <string>

#include "src/core/character/CharacterBoneId.hpp"

// Stable Character.* animation property mapping shared by the Animation
// Studio registry, the Human Character Studio controller and the walk/
// validation project builders. Every articulated skeleton bone owns exactly
// one rotation channel:
//   Character.<CompactDisplayName>.Rotation
// where CompactDisplayName drops spaces, underscores, hyphens and dots.
class CharacterPropertyChannels {
public:
    static std::string compactBoneName(CharacterBoneId bone);
    static std::string bonePropertyId(CharacterBoneId bone);
    // Resolves a Character.* property suffix (the part after "Character.") to
    // a skeleton bone. Accepts the compact display-name form and the explicit
    // "Bone.<stable-key>.Rotation" form.
    static bool boneFromPropertySuffix(const std::string& suffix,
                                       CharacterBoneId& out);
};
