#pragma once

#include <cstdint>
#include <string>

#include "src/geometry/procedural/ProceduralTextureFamily.hpp"

// One named procedural material recipe in the expanded material library.
// Existing source-profile recipes reference their base catalogue profile;
// expanded subtype recipes (newSubtype=true) reference a newly authored
// subtype and its own categorized shader file under
// shaders/includes/procedural/materials/<category>/.
struct ProceduralMaterialRecipe {
    std::string id;
    std::string name;
    std::string category;
    std::string description;
    ProceduralTextureFamily family = ProceduralTextureFamily::Ground;
    uint32_t subtype = 0;
    uint32_t baseProfile = 0;
    std::string shaderFile;
    bool newSubtype = false;
};
