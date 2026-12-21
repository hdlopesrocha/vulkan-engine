#pragma once

#include <array>
#include <cstdint>

#include "src/geometry/procedural/lab/ProceduralTextureLabState.hpp"

// Time-evolving multi-biome Lab composition for the "procedural" word
// cinematic. Eight natural procedural catalogue materials (desert sand,
// grassland, forest floor, wetland mud, mossy rock, canyon rock, alpine rock
// and snow) are laid out as overlapping left-to-right biome bands spanning the
// normalized word X axis. `apply(time, state)` animates the band positions and
// widths, per-biome dominance and the shader flow phase, while
// `initialize(state)` provides the deterministic starting composition.
class ProceduralBiomeTextRuntime {
public:
    using Biome = std::array<uint32_t, 8>;

    ProceduralBiomeTextRuntime();

    // Catalogue indices of the eight natural biomes in left-to-right order.
    static const Biome& biomeBaseMaterials();
    static const char* biomeName(uint32_t index);
    uint32_t biomeCount() const { return static_cast<uint32_t>(biomeBaseMaterials().size()); }

    // Rebuilds the fixed composition (entries, graphs, distribution, mapping
    // transform) for the cinematic word. Deterministic.
    void initialize(ProceduralTextureLabState& state) const;
    // Applies the time-evolving biome bands / flow phase at local time
    // `timeSeconds` and touches the state revision. Initializes first when the
    // state does not already hold the expected eight entries.
    void apply(float timeSeconds, ProceduralTextureLabState& state) const;

    // Test/inspection helpers: normalized band [start, end] for biome `index`
    // at `timeSeconds` (clamped to [0,1]).
    struct Band {
        float start = 0.0f;
        float end = 1.0f;
        float intensity = 1.0f;
        float amount = 1.0f;
    };
    Band bandAt(uint32_t index, float timeSeconds) const;

private:
    static bool hasExpectedLayout(const ProceduralTextureLabState& state);
};
