#pragma once

#include <bit>
#include <cstdint>

#include <glm/glm.hpp>

// CPU-side knobs shared by the card builder and the renderer. The builder uses
// density/size/jitter/cards-per-cluster/leaf type/seed; the renderer uses
// enabled/alphaCutoff/wind/cull/tint. One value type keeps the editor, the
// loader and the GPU draw in sync.
//
// The per-card LOD (rank 0..15 packed in FoliageInstance::atlasCell) needs no
// setting: Foliage.vert derives the 16/8/4 rank limits from the card's
// projected size, and cullDistance remains the only far-range knob.
namespace foliage {

struct FoliageSettings {
    bool enabled = true;

    // Builder
    float density = 1.0f;        // fraction of foliage clusters that get cards
    float size = 0.55f;          // card size relative to the cluster extents
    float sizeJitter = 0.45f;    // +/- fraction per card
    int cardsPerCluster = 16;    // 1..32 leaf cards emitted per cluster
    int leafTypeOverride = -1;   // -1 = family pair, else exact atlas cell 0..5
    std::uint32_t seed = 7u;     // deterministic card scatter seed

    // Wind / draw
    float windStrength = 1.0f;       // user multiplier for update()'s ambient wind
    float flutterAmplitude = 0.22f;  // card-size fraction of leaf flutter
    float flutterFrequency = 3.2f;   // radians per second scale
    float branchSway = 0.18f;        // card-size fraction of height-based sway
    float cullDistance = 2500.0f;    // 0 = never cull; cards fade out at the edge
    float alphaCutoff = 0.35f;       // alpha below this is discarded

    // Multiplies the atlas albedo (family and per-instance tints are applied
    // on top by the builder).
    glm::vec3 tint{1.0f};

    bool operator==(const FoliageSettings&) const = default;
};

// FNV-1a over the builder-only fields (density, size, jitter, cards per
// cluster, leaf override, seed, tint). Render-only knobs are excluded so
// toggling wind/cull/alpha does not rebuild the card vector. LayerFoliage
// stores the loader's hash; MyApp compares it before reusing the worker-built
// instances, which closes the load-time settings race that the dirty flag
// alone could not detect.
inline std::uint64_t hashSettings(const FoliageSettings& settings) {
    std::uint64_t hash = 1469598103934665603ull;
    auto mix = [&hash](std::uint64_t value) {
        hash ^= value;
        hash *= 1099511628211ull;
    };
    auto mixFloat = [&mix](float value) {
        mix(static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(value)));
    };
    mixFloat(settings.density);
    mixFloat(settings.size);
    mixFloat(settings.sizeJitter);
    mix(static_cast<std::uint64_t>(
        static_cast<std::uint32_t>(settings.cardsPerCluster)));
    mix(static_cast<std::uint64_t>(
        static_cast<std::uint32_t>(settings.leafTypeOverride)));
    mix(settings.seed);
    mixFloat(settings.tint.r);
    mixFloat(settings.tint.g);
    mixFloat(settings.tint.b);
    return hash;
}

} // namespace foliage
