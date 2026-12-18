#pragma once

#include <cstdint>
#include <vector>

#include "src/core/math/TileablePerlinNoiseSettings.hpp"

// CPU generator for seamless, tileable fBm Perlin noise used as a blend mask by
// the two mixing levels. The main rendering shaders never evaluate Perlin: the
// slices generated here are uploaded once as an R8 texture array and sampled by
// the group/terrain mixers.
//
// Tiling is exact: every octave wraps its integer lattice at its own period, so
// the tile repeats without a seam at any frequency multiple. Sampling is in
// world space with a continuous UV, which keeps chunk borders invisible.
class TileablePerlinNoise {
public:
    // Generate one 8-bit R8 slice, values in [0,255] with 128 = 0 noise.
    // The result is normalized to use the full range (deterministic per seed)
    // so contrast shaping in the shader starts from a consistent distribution.
    static std::vector<uint8_t> generate(const TileablePerlinNoiseSettings& settings);

    // Exact per-slice settings used by generateSlices (hashed seed, varied
    // base frequency/octaves). Exposed so CPU/GPU consumers and debug UI report
    // the real generation parameters.
    static TileablePerlinNoiseSettings sliceSettings(const TileablePerlinNoiseSettings& settings, uint32_t index);

    // Convenience: fill `sliceCount` slices from `settings`, advancing the seed
    // deterministically per slice so the slices are decorrelated but stable.
    static std::vector<std::vector<uint8_t>> generateSlices(
        const TileablePerlinNoiseSettings& settings, uint32_t sliceCount);
};
