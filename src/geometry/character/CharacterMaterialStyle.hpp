#pragma once

// Shading family stored per primitive and forwarded to the dynamic SDF
// character shading path. Values match the GLSL RM_CHAR_STYLE_* constants.
enum class CharacterMaterialStyle : uint32_t {
    Skin = 0,
    Shirt = 1,
    Pants = 2,
    Shoes = 3,
    Hair = 4,
    Eye = 5,
    Count
};
