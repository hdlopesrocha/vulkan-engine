#pragma once

#include <cstdint>

// Which mask source a GroupMixerSettings / TerrainGroupMixer samples.
// Perlin reads the precomputed tileable fBm slices; Voronoi is evaluated
// analytically from its own parameters, so every knob stays artist-editable.
enum class MixingNoiseType : uint32_t {
    Perlin = 0,
    Voronoi = 1,
};

constexpr const char* mixingNoiseTypeName(MixingNoiseType type) {
    return type == MixingNoiseType::Voronoi ? "Voronoi" : "Perlin";
}
