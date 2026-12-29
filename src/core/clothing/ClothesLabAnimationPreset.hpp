#pragma once

#include <cstdint>

// Animation/pose preview modes used by the Clothes Lab workspace. Static
// presets delegate to PosePresetCatalogue; Walking evaluates CharacterGait.
enum class ClothesLabAnimationPreset : uint32_t {
    Idle = 0,
    Walking,
    ArmsRaised,
    ArmsExtended,
    ElbowBend,
    TorsoRotation,
    Squatting,
    KneeBend,
    Count
};
const char* clothesLabAnimationPresetKey(ClothesLabAnimationPreset preset);
const char* clothesLabAnimationPresetDisplayName(ClothesLabAnimationPreset preset);
bool clothesLabAnimationPresetFromKey(const char* key,
                                      ClothesLabAnimationPreset& out);
