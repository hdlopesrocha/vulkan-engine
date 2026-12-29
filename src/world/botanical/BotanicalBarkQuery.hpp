#pragma once

#include <cstdint>

// Per-sample botanical/environmental state fed to procedural bark and wood
// evaluation. Values are normalized unless named in metres.
struct BotanicalBarkQuery {
    float age01 = 0.5f;            // 0 sapling .. 1 ancient
    float diameterMeters = 0.35f;  // trunk/branch diameter
    float moisture = 0.45f;        // 0 dry .. 1 wet
    float sunExposure = 0.65f;     // 0 shaded .. 1 exposed
    float damage = 0.0f;           // 0 healthy .. 1 heavy wounds
    float corkRemoved = 0.0f;      // 0 intact .. 1 stripped cork
    float moss = 0.25f;            // local moss affinity
    float lichen = 0.25f;          // local lichen affinity
    std::uint32_t seed = 1u;       // deterministic variation/identity
};

inline float botanicalClamp01(float value) {
    return value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
}
