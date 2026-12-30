#pragma once

#include <cstdint>

// Explicit domain of a botanical material resolution. Procedural selects a
// generated Proc3 material base; LegacyImage selects a loaded source texture
// array layer. The mode is never inferred from the integer sign or MSB.
enum class BotanicalMaterialMode : std::uint8_t {
    Procedural = 0,
    LegacyImage = 1,
    Count
};

const char* botanicalMaterialModeKey(BotanicalMaterialMode mode);
bool botanicalMaterialModeFromKey(const char* key, BotanicalMaterialMode& out);
