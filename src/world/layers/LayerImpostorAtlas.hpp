#pragma once

#include <cstdint>
#include <vector>

// CPU-only billboard atlas shared by every placement of one baked tree model.
//
// `LayerImpostor` adds the per-scene world instances and hand-off distance.
// The atlas itself is immutable once `treeimpostor::bakeAtlas` returns, so the
// Main, Lisbon and Madeira forests can share the same nine baked models without
// copying the colour/normal/mip data.
struct LayerImpostorAtlas {
    // RGBA8 linear premultiplied albedo + coverage, fixed 3072x1024 layout.
    std::vector<uint8_t> atlas;
    // Mip levels 1..kMipLevels-1, tightly packed RGBA8.
    std::vector<std::vector<uint8_t>> mips;
    // RGBA8 octahedral tree-space normal (RG), leaf coverage (B), AO (A).
    std::vector<uint8_t> normalAtlas;
    // Asset-space framing (world units before the per-instance scale).
    float canonicalHeight = 1.0f;
    float canonicalWidth = 1.0f;
    // Bumped when the generated tree/solids change; used by the asset cache.
    uint64_t revision = 0;
};
