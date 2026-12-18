#pragma once

#include <cstdint>

// Generation settings for one seamless fBm Perlin slice. Owned by
// TileablePerlinNoise but kept in its own header so every public type has a
// single .hpp file (docs/specs/coding-rules.md).
struct TileablePerlinNoiseSettings {
    // Power of two is strongly recommended; any size >= 2 works.
    uint32_t resolution = 256;
    // Integer lattice cells across the tile for the first octave.
    uint32_t baseFrequency = 4;
    uint32_t octaves = 4;
    float persistence = 0.5f;
    float lacunarity = 2.0f;
    uint32_t seed = 1;
};
