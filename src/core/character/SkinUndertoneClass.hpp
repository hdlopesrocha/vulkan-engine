#pragma once

#include <cstdint>

// Derived appearance classification for the dermatological pigmentation model.
// This is a colour-model output derived from the optical reflectance of an
// authored individual, never an identity, ethnicity, race or population group.
enum class SkinUndertoneClass : uint32_t {
    Neutral = 0,
    Warm,
    Cool,
    Olive,
    Count
};

const char* skinUndertoneClassName(SkinUndertoneClass value);
