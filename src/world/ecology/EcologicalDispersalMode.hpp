#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

// Deterministic seed-dispersal kernel used by long-term ecological evolution.
// Wind uses the configured wind/anisotropic direction; animal/gravity/water
// use bounded falloff kernels with deterministic per-species hash streams.
enum class EcologicalDispersalMode : std::uint8_t {
    Wind = 0,
    Animal,
    Gravity,
    Water,
    Count
};

inline constexpr std::size_t kEcologicalDispersalModeCount =
    static_cast<std::size_t>(EcologicalDispersalMode::Count);

inline const char* ecologicalDispersalModeName(EcologicalDispersalMode mode) {
    switch (mode) {
        case EcologicalDispersalMode::Wind: return "Wind";
        case EcologicalDispersalMode::Animal: return "Animal";
        case EcologicalDispersalMode::Gravity: return "Gravity";
        case EcologicalDispersalMode::Water: return "Water";
        default: return "?";
    }
}

inline EcologicalDispersalMode ecologicalDispersalModeFromName(const char* name) {
    if (!name) return EcologicalDispersalMode::Wind;
    const std::string_view text(name);
    if (text == "animal" || text == "Animal") return EcologicalDispersalMode::Animal;
    if (text == "gravity" || text == "Gravity") return EcologicalDispersalMode::Gravity;
    if (text == "water" || text == "Water") return EcologicalDispersalMode::Water;
    return EcologicalDispersalMode::Wind;
}
