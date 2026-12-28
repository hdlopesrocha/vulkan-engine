#include "src/world/vegetation/VegetationLayer.hpp"

const char* vegetationLayerName(VegetationLayer layer) {
    switch (layer) {
        case VegetationLayer::Tree: return "Tree";
        case VegetationLayer::SmallTree: return "Small Tree";
        case VegetationLayer::Shrub: return "Shrub";
        case VegetationLayer::Grass: return "Grass";
        case VegetationLayer::GroundCover: return "Ground Cover";
        case VegetationLayer::Rock: return "Rock";
        case VegetationLayer::Count: return "Count";
        default: return "Unknown";
    }
}
