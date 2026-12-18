#pragma once

#include <cstdint>

// One explicitly assigned texture variation of a Material Group. The material
// index is an existing brush / material index from the scene material table
// (it selects the texture layer and the per-material shading parameters through
// the brush map). Variations are never chosen randomly: the list is authored,
// and the group mixer only interpolates between these entries.
struct MaterialVariation {
    // Existing material index (scene material table / octree brush index).
    uint32_t materialIndex = 0;
    // Relative participation weight in the group blend (>= 0).
    float weight = 1.0f;
    // Per-variation noise bias in [-1..1]: shifts the smooth partition so a
    // variation can own more or less of the surface without changing weights.
    float bias = 0.0f;
    // Reserved for future per-variation flags (e.g. slope gating). Kept in the
    // CPU and GPU records so the layout can grow without touching the octree.
    uint32_t flags = 0;
};
