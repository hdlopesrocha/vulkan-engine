#pragma once

#include <cstdint>

#include "src/core/character/AnatomicalLayer.hpp"

// Shading family stored per primitive and forwarded to the dynamic SDF
// character shading path. Values 0..5 match the original GLSL
// RM_CHAR_STYLE_* constants and are preserved; tissue styles append.
enum class CharacterMaterialStyle : uint32_t {
    Skin = 0,
    Shirt = 1,
    Pants = 2,
    Shoes = 3,
    Hair = 4,
    Eye = 5,
    Bone = 6,
    Muscle = 7,
    Tendon = 8,
    Fascia = 9,
    Fat = 10,
    VisceralFat = 11,
    Teeth = 12,
    Gums = 13,
    Nail = 14,
    Cartilage = 15,
    EyeSclera = 16,
    EyeIris = 17,
    EyePupil = 18,
    SkinEpidermis = 19,
    SkinDermis = 20,
    Mucosa = 21,
    Tongue = 22,
    Ligament = 23,
    EyeCornea = 24,
    Eyelash = 25,
    LipVermilion = 26,
    Brain = 27,
    DentalEnamel = 28,
    DentalDentin = 29,
    DentalPulp = 30,
    DentalCementum = 31,
    PeriodontalLigament = 32,
    AlveolarBone = 33,
    NucleusPulposus = 34,
    Count
};

inline constexpr size_t kCharacterMaterialStyleCount =
    static_cast<size_t>(CharacterMaterialStyle::Count);

const char* characterMaterialStyleKey(CharacterMaterialStyle style);
const char* characterMaterialStyleDisplayName(CharacterMaterialStyle style);
bool characterMaterialStyleFromKey(const char* key,
                                   CharacterMaterialStyle& out);
CharacterMaterialStyle characterMaterialStyleForLayer(AnatomicalLayer layer);
