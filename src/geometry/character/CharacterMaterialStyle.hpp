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
    // Task 14 cardiopulmonary / vascular materials (appended).
    LungParenchyma = 35,
    Bronchus = 36,
    Bronchiole = 37,
    Alveolus = 38,
    Pleura = 39,
    Myocardium = 40,
    Endocardium = 41,
    Epicardium = 42,
    Pericardium = 43,
    HeartValve = 44,
    Conduction = 45,
    CoronaryArtery = 46,
    CoronaryVein = 47,
    PulmonaryArtery = 48,
    PulmonaryVein = 49,
    SystemicArtery = 50,
    SystemicVein = 51,
    Capillary = 52,
    FlowMarker = 53,
    // Task 15 digestive / accessory-organ materials (appended; 10 entries =>
    // 64 total styles still fit the 64-slot style + 64 * layer packing).
    OralMucosa = 54,
    SalivaryGland = 55,
    PharynxEsophagus = 56,
    StomachWall = 57,
    StomachMucosa = 58,
    IntestinalWall = 59,
    IntestinalMucosa = 60,
    Liver = 61,
    BiliaryTree = 62,
    Pancreas = 63,
    Count
};

inline constexpr size_t kCharacterMaterialStyleCount =
    static_cast<size_t>(CharacterMaterialStyle::Count);

const char* characterMaterialStyleKey(CharacterMaterialStyle style);
const char* characterMaterialStyleDisplayName(CharacterMaterialStyle style);
bool characterMaterialStyleFromKey(const char* key,
                                   CharacterMaterialStyle& out);
// Maps a CPU/UI/SDF material style to the compact 0..34 GPU palette style
// used by the flat solid-shade shader. Task 14 styles (35..53) alias existing
// tissue families so the flat RADV cold-compile SPIR-V stays unchanged; the
// packed group layer/style word stores the true CPU style for attribution.
CharacterMaterialStyle characterMaterialShaderStyle(CharacterMaterialStyle style);
CharacterMaterialStyle characterMaterialStyleForLayer(AnatomicalLayer layer);
