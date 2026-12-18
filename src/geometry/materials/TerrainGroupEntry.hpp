#pragma once

#include <cstdint>

// One Material Group participating in a Terrain Group Mixer. `primaryMaterial`
// pins the group variation the Land Brush assigned for this transition (for
// example Grass_001 in a grass/sand seam); 0 means "first variation". The pin
// keeps the brush's assignment authoritative while the group's own mixer adds
// natural variation around it.
struct TerrainGroupEntry {
    uint32_t group = 0;
    uint32_t primaryMaterial = 0;
    // Relative participation weight of the whole group (>= 0).
    float weight = 1.0f;
    // Reserved for future per-entry gates (slope, biome). Kept so the GPU
    // record can grow without changing the octree representation.
    uint32_t flags = 0;
};
