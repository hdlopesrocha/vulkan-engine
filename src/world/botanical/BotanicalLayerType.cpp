#include "src/world/botanical/BotanicalLayerType.hpp"

#include <cstring>

const char* botanicalLayerTypeName(BotanicalLayerType layer) {
    switch (layer) {
        case BotanicalLayerType::Roots:               return "Roots";
        case BotanicalLayerType::StructuralSystem:    return "Structural system";
        case BotanicalLayerType::BarkSurface:         return "Bark and surface";
        case BotanicalLayerType::Foliage:             return "Foliage";
        case BotanicalLayerType::Reproductive:        return "Reproductive structures";
        case BotanicalLayerType::SecondaryVegetation: return "Secondary vegetation";
        default:                                      return "?";
    }
}

const char* botanicalLayerStableKey(BotanicalLayerType layer) {
    switch (layer) {
        case BotanicalLayerType::Roots:               return "roots";
        case BotanicalLayerType::BarkSurface:         return "bark-surface";
        case BotanicalLayerType::StructuralSystem:    return "structural-system";
        case BotanicalLayerType::Foliage:             return "foliage";
        case BotanicalLayerType::Reproductive:        return "reproductive";
        case BotanicalLayerType::SecondaryVegetation: return "secondary-vegetation";
        default:                                      return "unknown";
    }
}

bool botanicalLayerTypeFromKey(const char* key, BotanicalLayerType& out) {
    if (!key) return false;
    for (std::size_t i = 0; i < kBotanicalLayerTypeCount; ++i) {
        const auto layer = static_cast<BotanicalLayerType>(i);
        if (std::strcmp(key, botanicalLayerStableKey(layer)) == 0) {
            out = layer;
            return true;
        }
    }
    return false;
}
