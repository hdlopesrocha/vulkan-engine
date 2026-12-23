#pragma once

namespace tree {

// Species-specific flower/fruit/conifer cone structures placed and exported as
// precomputed botanical features.
enum class BotanicalFeatureType {
    Acorn = 0,
    ChestnutHusk,
    Almond,
    Fig,
    EucalyptusFlower,
    EucalyptusCapsule,
    StrawberryFruit,
    PineCone,
    OliveFruit,
    CarobPod,
    Catkin,
    Blossom,
    BeechNut,
    Samara,
    LindenFlower,
    Berry,
    Nutlet,
    Banana,
    Count
};

inline const char* botanicalFeatureTypeName(BotanicalFeatureType type) {
    switch (type) {
        case BotanicalFeatureType::Acorn:           return "Acorn";
        case BotanicalFeatureType::ChestnutHusk:    return "Chestnut husk";
        case BotanicalFeatureType::Almond:          return "Almond";
        case BotanicalFeatureType::Fig:             return "Fig";
        case BotanicalFeatureType::EucalyptusFlower:return "Eucalyptus flower";
        case BotanicalFeatureType::EucalyptusCapsule:return "Eucalyptus capsule";
        case BotanicalFeatureType::StrawberryFruit: return "Strawberry-tree fruit";
        case BotanicalFeatureType::PineCone:        return "Pine cone";
        case BotanicalFeatureType::OliveFruit:      return "Olive fruit";
        case BotanicalFeatureType::CarobPod:        return "Carob pod";
        case BotanicalFeatureType::Catkin:          return "Catkin";
        case BotanicalFeatureType::Blossom:         return "Blossom";
        case BotanicalFeatureType::BeechNut:        return "Beech nut";
        case BotanicalFeatureType::Samara:          return "Samara";
        case BotanicalFeatureType::LindenFlower:    return "Linden flower";
        case BotanicalFeatureType::Berry:           return "Berry";
        case BotanicalFeatureType::Nutlet:          return "Nutlet";
        case BotanicalFeatureType::Banana:          return "Banana fruit";
        default:                                    return "?";
    }
}

inline bool botanicalFeatureIsFlower(BotanicalFeatureType type) {
    switch (type) {
        case BotanicalFeatureType::EucalyptusFlower:
        case BotanicalFeatureType::Catkin:
        case BotanicalFeatureType::Blossom:
        case BotanicalFeatureType::LindenFlower:
            return true;
        default:
            return false;
    }
}

} // namespace tree
