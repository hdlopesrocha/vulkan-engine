#pragma once

#include <cstdint>

// Semantic colour slot for a procedurally generated wildlife body part.
// The renderer resolves the slot against the species profile's sanitized
// bodyColor/secondaryColor/accentColor palette and writes the resulting RGB
// albedo plus this slot id into the shared dynamic-SDF record.
enum class WildlifePaletteSlot : std::uint32_t {
    Body = 0u,
    Secondary = 1u,
    Accent = 2u,
    Count = 3u
};

inline constexpr std::uint32_t kWildlifePaletteSlotCount =
    static_cast<std::uint32_t>(WildlifePaletteSlot::Count);

inline const char* wildlifePaletteSlotName(WildlifePaletteSlot slot) {
    switch (slot) {
        case WildlifePaletteSlot::Body: return "body";
        case WildlifePaletteSlot::Secondary: return "secondary";
        case WildlifePaletteSlot::Accent: return "accent";
        default: return "?";
    }
}
