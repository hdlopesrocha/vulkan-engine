#include "src/world/plants/PlantFamily.hpp"

#include <algorithm>
#include <cstring>

namespace plantbiome {

const char* familyName(PlantFamily family) {
    switch (family) {
        case PlantFamily::Cactus: return "Saguaro Cactus";
        case PlantFamily::Agave: return "Spiral Agave";
        case PlantFamily::Yucca: return "Flowering Yucca";
        case PlantFamily::Sunflower: return "Desert Sunflower";
        default: return "?";
    }
}

const char* generationName(PlantFamily, size_t generation) {
    return generation == 0 ? "Young" : "Mature";
}

const char* layerName(PlantFamily family, size_t generation) {
    switch (family) {
        case PlantFamily::Cactus:
            return generation == 0 ? "Saguaro Cactus - Young"
                                   : "Saguaro Cactus - Mature";
        case PlantFamily::Agave:
            return generation == 0 ? "Spiral Agave - Young"
                                   : "Spiral Agave - Mature";
        case PlantFamily::Yucca:
            return generation == 0 ? "Flowering Yucca - Young"
                                   : "Flowering Yucca - Mature";
        case PlantFamily::Sunflower:
            return generation == 0 ? "Desert Sunflower - Young"
                                   : "Desert Sunflower - Mature";
        default:
            return "Desert Plants";
    }
}

int plantLayerIndexForName(const char* name) {
    if (!name) return -1;
    for (size_t family = 0; family < kPlantFamilyCount; ++family) {
        for (size_t generation = 0; generation < kPlantGenerations;
             ++generation) {
            if (std::strcmp(name,
                            layerName(static_cast<PlantFamily>(family),
                                      generation)) == 0) {
                return static_cast<int>(family * kPlantGenerations +
                                        generation);
            }
        }
    }
    return -1;
}

} // namespace plantbiome
