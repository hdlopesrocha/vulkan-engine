#include "src/core/clothing/ClothesLabAnimationPreset.hpp"

#include <cstring>

const char* clothesLabAnimationPresetKey(ClothesLabAnimationPreset preset) {
    switch (preset) {
        case ClothesLabAnimationPreset::Idle: return "idle";
        case ClothesLabAnimationPreset::Walking: return "walking";
        case ClothesLabAnimationPreset::ArmsRaised: return "arms_raised";
        case ClothesLabAnimationPreset::ArmsExtended: return "arms_extended";
        case ClothesLabAnimationPreset::ElbowBend: return "elbow_bend";
        case ClothesLabAnimationPreset::TorsoRotation: return "torso_rotation";
        case ClothesLabAnimationPreset::Squatting: return "squatting";
        case ClothesLabAnimationPreset::KneeBend: return "knee_bend";
        case ClothesLabAnimationPreset::Count: break;
    }
    return "unknown";
}

const char* clothesLabAnimationPresetDisplayName(
    ClothesLabAnimationPreset preset) {
    switch (preset) {
        case ClothesLabAnimationPreset::Idle: return "Idle";
        case ClothesLabAnimationPreset::Walking: return "Walking";
        case ClothesLabAnimationPreset::ArmsRaised: return "Arms Raised";
        case ClothesLabAnimationPreset::ArmsExtended: return "Arms Extended";
        case ClothesLabAnimationPreset::ElbowBend: return "Elbow Bending";
        case ClothesLabAnimationPreset::TorsoRotation: return "Torso Rotation";
        case ClothesLabAnimationPreset::Squatting: return "Squatting";
        case ClothesLabAnimationPreset::KneeBend: return "Knee Bending";
        case ClothesLabAnimationPreset::Count: break;
    }
    return "Unknown";
}

bool clothesLabAnimationPresetFromKey(const char* key,
                                      ClothesLabAnimationPreset& out) {
    if (!key) return false;
    for (uint32_t i = 0;
         i < static_cast<uint32_t>(ClothesLabAnimationPreset::Count); ++i) {
        const auto preset = static_cast<ClothesLabAnimationPreset>(i);
        if (std::strcmp(clothesLabAnimationPresetKey(preset), key) == 0) {
            out = preset;
            return true;
        }
    }
    return false;
}
