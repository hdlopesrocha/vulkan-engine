#include "src/world/plants/PlantInfo.hpp"

namespace plantbiome {

PlantInfo plantInfo(PlantFamily family, size_t generation) {
    PlantInfo info;
    info.family = family;
    info.generation = generation < kPlantGenerations ? generation : 0;
    info.materialIndex = 82; // Abstract_Organic_004: green organic surface
    switch (family) {
        case PlantFamily::Cactus:
            info.patternCount = info.generation == 0 ? 8 : 13; // rib count
            info.worldHeight = info.generation == 0 ? 3.0f : 5.2f;
            info.stemColor = glm::vec3(0.22f, 0.42f, 0.18f);
            info.foliageTint = glm::vec3(1.0f);
            info.cardFamily = foliage::TreeFamily::Pine;
            info.leafCellBase = 4;
            info.patternName = "Fibonacci rib spirals";
            break;
        case PlantFamily::Agave:
            info.patternCount = info.generation == 0 ? 13 : 21;
            info.worldHeight = info.generation == 0 ? 1.4f : 2.2f;
            info.stemColor = glm::vec3(0.38f, 0.50f, 0.34f);
            info.foliageTint = glm::vec3(1.0f);
            info.cardFamily = foliage::TreeFamily::Pine;
            info.leafCellBase = 4;
            info.patternName = "Golden-angle leaf rosette";
            break;
        case PlantFamily::Yucca:
            info.patternCount = info.generation == 0 ? 21 : 34;
            info.worldHeight = info.generation == 0 ? 2.2f : 3.8f;
            info.stemColor = glm::vec3(0.34f, 0.45f, 0.24f);
            info.foliageTint = glm::vec3(1.05f, 0.96f, 0.72f);
            info.cardFamily = foliage::TreeFamily::Pine;
            info.leafCellBase = 4;
            info.patternName = "Fibonacci sword rosette + spiral spike";
            break;
        case PlantFamily::Sunflower:
            info.patternCount = info.generation == 0 ? 13 : 21;
            info.worldHeight = info.generation == 0 ? 1.2f : 2.0f;
            info.stemColor = glm::vec3(0.28f, 0.48f, 0.20f);
            info.foliageTint = glm::vec3(1.35f, 1.05f, 0.30f);
            info.cardFamily = foliage::TreeFamily::CorkOak;
            info.leafCellBase = 0;
            info.patternName = "Fibonacci phyllotaxis disc";
            break;
        default:
            info.patternCount = 0;
            info.worldHeight = 1.0f;
            info.patternName = "?";
            break;
    }
    return info;
}

} // namespace plantbiome
