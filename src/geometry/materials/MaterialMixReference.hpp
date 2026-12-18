#pragma once

#include <cstdint>

#include "src/geometry/materials/MaterialMixDefinition.hpp"
#include "src/geometry/materials/MaterialMixMode.hpp"

// CPU-side resolution result for a brush index. Mirrors the GPU
// MaterialMixRef record (src/render/gpu/ssbo/MaterialMixRefGpu.hpp).
struct MaterialMixReference {
    MaterialMixMode mode = MaterialMixMode::Direct;
    uint32_t index = 0;    // group id (Group) or terrain mixer id (TerrainMix)
    uint32_t primary = 0;  // material index whose params/layer stay authoritative
    uint32_t flags = 0;

    static MaterialMixReference direct(uint32_t material) {
        return MaterialMixReference{MaterialMixMode::Direct, 0u, material, 0u};
    }
};
