#pragma once

#include <array>

#include <glm/glm.hpp>

namespace treebiome {

// One family's biome gate and forest-potential offset. The material list is
// terminated by -1. Cork keeps to the lush grass bands, eucalyptus to the
// leaf-litter/dirt bands and pine to the drier bare-dirt band; the offsets make
// the grove fields independent so two families do not stamp the same region.
// See placementProfile() in TreeBiomeCatalog.hpp.
struct PlacementProfile {
    std::array<int, 3> materials{{-1, -1, -1}};
    glm::vec2 noiseOffset{0.0f};
    float materialBias[3]{0.0f, 0.0f, 0.0f};
};

} // namespace treebiome
