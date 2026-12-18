#pragma once

#include <glm/glm.hpp>

#include "src/world/plants/PlantFamily.hpp"
#include "src/world/trees/foliage/FoliageTreeFamily.hpp"

// Catalogue metadata for one desert plant (family, generation). The values
// drive generation, near SDF material assignment, leaf-card atlas selection
// and the baked impostor palette.
namespace plantbiome {

struct PlantInfo {
    PlantFamily family = PlantFamily::Cactus;
    size_t generation = 0;
    // Primary Fibonacci pattern count: cactus ribs, agave leaves, yucca
    // leaves or sunflower disc clusters.
    int patternCount = 0;
    // World-space height (metres) of a placement with scale 1.
    float worldHeight = 1.0f;
    // Scene material used for the near SDF (Abstract_Organic_004 by default).
    int materialIndex = 82;
    // sRGB stem/leaf average used by the impostor baker.
    glm::vec3 stemColor{0.30f, 0.42f, 0.20f};
    // Multiplicative tint for leaf cards and the baked leaf mask.
    glm::vec3 foliageTint{1.0f};
    // Leaf-atlas family whose cell pair feeds the cards/impostor.
    foliage::TreeFamily cardFamily = foliage::TreeFamily::Pine;
    // First atlas cell of the pair (0/2/4); passed to bakeAtlas.
    int leafCellBase = 4;
    const char* patternName = "";
};

PlantInfo plantInfo(PlantFamily family, size_t generation);

} // namespace plantbiome
