#pragma once

#include <cstdint>
#include <string>

#include "src/geometry/procedural/ProceduralTextureFamily.hpp"
#include "src/geometry/procedural/ProceduralTextureSettings.hpp"

// One entry of the `.vkprocedural` document: the catalogue identity plus every
// authored ProceduralTextureSettings field for one source material base.
struct ProceduralTextureEntry {
    uint32_t baseIndex = 0;
    std::string name;
    ProceduralTextureFamily family = ProceduralTextureFamily::Ground;
    ProceduralTextureSettings settings;
};
