#pragma once

#include <cstdint>

// How a single brush / material index resolves on the GPU.
enum class MaterialMixMode : uint32_t {
    // Sample the material's own texture layer (legacy one-material path).
    Direct = 0,
    // Blend the variations of one Material Group (level 1 only).
    Group = 1,
    // Evaluate a Terrain Group Mixer (level 2, with level 1 inside).
    TerrainMix = 2,
    // Explicit weighted blend of material ids in a shared TextureMixer record.
    // No noise and no third mixing level: weights are authored constants.
    TextureMix = 3,
};
