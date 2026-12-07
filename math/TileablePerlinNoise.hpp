#pragma once

#include <cstdint>
#include <vector>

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
    struct Settings {
        // Power of two is strongly recommended; any size >= 2 works.
        uint32_t resolution = 256;
        // Integer lattice cells across the tile for the first octave.
        uint32_t baseFrequency = 4;
        uint32_t octaves = 4;
        float persistence = 0.5f;
        float lacunarity = 2.0f;
        uint32_t seed = 1;
    };

    // Generate one 8-bit R8 slice, values in [0,255] with 128 = 0 noise.
    // The result is normalized to use the full range (deterministic per seed)
    // so contrast shaping in the shader starts from a consistent distribution.
    static std::vector<uint8_t> generate(const Settings& settings);

    // Exact per-slice settings used by generateSlices (hashed seed, varied
    // base frequency/octaves). Exposed so CPU/GPU consumers and debug UI report
    // the real generation parameters.
    static Settings sliceSettings(const Settings& settings, uint32_t index);

    // Convenience: fill `sliceCount` slices from `settings`, advancing the seed
    // deterministically per slice so the slices are decorrelated but stable.
    static std::vector<std::vector<uint8_t>> generateSlices(const Settings& settings,
                                                            uint32_t sliceCount);
};
