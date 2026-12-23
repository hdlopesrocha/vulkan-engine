#include "src/world/characters/CharacterPropertyChannels.hpp"

namespace {

constexpr const char* kRotationSuffix = ".Rotation";
constexpr size_t kRotationSuffixLength = 9;

std::string compactText(const char* text) {
    std::string compact;
    if (!text) return compact;
    for (const char* p = text; *p; ++p) {
        if (*p != ' ' && *p != '_' && *p != '-' && *p != '.')
            compact.push_back(*p);
    }
    return compact;
}

}  // namespace

std::string CharacterPropertyChannels::compactBoneName(CharacterBoneId bone) {
    return compactText(characterBoneDisplayName(bone));
}

std::string CharacterPropertyChannels::bonePropertyId(CharacterBoneId bone) {
    return std::string("Character.") + compactBoneName(bone) + kRotationSuffix;
}

bool CharacterPropertyChannels::boneFromPropertySuffix(const std::string& suffix,
                                                       CharacterBoneId& out) {
    // Generic stable-key form: "Bone.<stable-key>.Rotation".
    if (suffix.rfind("Bone.", 0) == 0 &&
        suffix.size() > 5 + kRotationSuffixLength &&
        suffix.compare(suffix.size() - kRotationSuffixLength,
                       kRotationSuffixLength, kRotationSuffix) == 0) {
        const std::string middle =
            suffix.substr(5, suffix.size() - 5 - kRotationSuffixLength);
        return characterBoneFromKey(("skeleton." + middle).c_str(), out);
    }
    if (suffix.size() <= kRotationSuffixLength ||
        suffix.compare(suffix.size() - kRotationSuffixLength,
                       kRotationSuffixLength, kRotationSuffix) != 0) {
        return false;
    }
    const std::string compact =
        compactText(suffix.substr(0, suffix.size() - kRotationSuffixLength).c_str());
    if (compact.empty()) return false;
    for (size_t i = 0; i < kCharacterBoneCount; ++i) {
        const auto bone = static_cast<CharacterBoneId>(i);
        if (compactBoneName(bone) == compact) {
            out = bone;
            return true;
        }
    }
    return false;
}
