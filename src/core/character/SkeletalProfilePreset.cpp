#include "src/core/character/SkeletalProfilePreset.hpp"

#include <cstring>

const char* skeletalProfilePresetKey(SkeletalProfilePreset preset) {
    switch (preset) {
        case SkeletalProfilePreset::Custom: return "custom";
        case SkeletalProfilePreset::Male: return "male";
        case SkeletalProfilePreset::Female: return "female";
        case SkeletalProfilePreset::Count: break;
    }
    return "custom";
}

const char* skeletalProfilePresetDisplayName(SkeletalProfilePreset preset) {
    switch (preset) {
        case SkeletalProfilePreset::Custom: return "Custom Morphology";
        case SkeletalProfilePreset::Male: return "Male Skeleton";
        case SkeletalProfilePreset::Female: return "Female Skeleton";
        case SkeletalProfilePreset::Count: break;
    }
    return "Custom Morphology";
}

bool skeletalProfilePresetFromKey(const char* key,
                                  SkeletalProfilePreset& out) {
    if (!key) return false;
    for (size_t i = 0; i < kSkeletalProfilePresetCount; ++i) {
        const auto preset = static_cast<SkeletalProfilePreset>(i);
        if (std::strcmp(key, skeletalProfilePresetKey(preset)) == 0) {
            out = preset;
            return true;
        }
        if (std::strcmp(key, "neutral") == 0 &&
            preset == SkeletalProfilePreset::Custom) {
            out = preset;
            return true;
        }
    }
    return false;
}

float skeletalProfileReferenceStatureMeters(SkeletalProfilePreset preset) {
    switch (preset) {
        case SkeletalProfilePreset::Male: return 1.76f;
        case SkeletalProfilePreset::Female: return 1.62f;
        case SkeletalProfilePreset::Custom:
        case SkeletalProfilePreset::Count: break;
    }
    return 1.75f;
}
