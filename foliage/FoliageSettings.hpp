#pragma once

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

} // namespace foliage
