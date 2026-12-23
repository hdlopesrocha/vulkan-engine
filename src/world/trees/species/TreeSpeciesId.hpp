#pragma once

#include <cstddef>

namespace tree {

// Species identity for the data-driven procedural tree framework. Enum values
// 0..12 are the historical compatibility surface and must never change:
// CorkOak, HolmOak, PedunculateOak, MaritimePine, StonePine, Cypress, Willow,
// Birch, Poplar, Olive and the three generic archetypes. New botanical
// species start at 13. Compatibility aliases below map requested common names
// to the preserved historical ids.
enum class TreeSpeciesId {
    CorkOak = 0,
    HolmOak,
    PedunculateOak,
    MaritimePine,
    StonePine,
    Cypress,
    Willow,
    Birch,
    Poplar,
    Olive,
    GenericBroadleaf,
    GenericConifer,
    GenericShrub,
    StrawberryTree,
    PortugueseOak,
    Chestnut,
    Carob,
    Almond,
    Fig,
    Eucalyptus,
    Beech,
    Ash,
    Sycamore,
    Linden,
    Banana,
    CanaryLaurel,
    MadeiraMahogany,
    MadeiraTil,
    MadeiraHeather,
    MadeiraJuniper,
    Count
};

inline constexpr TreeSpeciesId EnglishOak = TreeSpeciesId::PedunculateOak;
inline constexpr TreeSpeciesId WhiteWillow = TreeSpeciesId::Willow;
inline constexpr TreeSpeciesId SilverBirch = TreeSpeciesId::Birch;
inline constexpr TreeSpeciesId BlackPoplar = TreeSpeciesId::Poplar;

inline constexpr std::size_t kTreeSpeciesCount =
    static_cast<std::size_t>(TreeSpeciesId::Count);

// 27 botanical species (historical 0..9, European 13..23 and Madeira/tropical
// 24..29) plus three generic archetypes.
inline constexpr std::size_t kBotanicalSpeciesCount = 27;

inline const char* treeSpeciesName(TreeSpeciesId id) {
    switch (id) {
        case TreeSpeciesId::CorkOak:         return "Cork Oak";
        case TreeSpeciesId::HolmOak:         return "Holm Oak";
        case TreeSpeciesId::PedunculateOak:  return "English Oak";
        case TreeSpeciesId::MaritimePine:    return "Maritime Pine";
        case TreeSpeciesId::StonePine:       return "Stone Pine";
        case TreeSpeciesId::Cypress:         return "Cypress";
        case TreeSpeciesId::Willow:          return "White Willow";
        case TreeSpeciesId::Birch:           return "Silver Birch";
        case TreeSpeciesId::Poplar:          return "Black Poplar";
        case TreeSpeciesId::Olive:           return "Olive";
        case TreeSpeciesId::GenericBroadleaf:return "Generic Broadleaf";
        case TreeSpeciesId::GenericConifer:  return "Generic Conifer";
        case TreeSpeciesId::GenericShrub:    return "Generic Shrub";
        case TreeSpeciesId::StrawberryTree:  return "Strawberry Tree";
        case TreeSpeciesId::PortugueseOak:   return "Portuguese Oak";
        case TreeSpeciesId::Chestnut:        return "Chestnut";
        case TreeSpeciesId::Carob:           return "Carob";
        case TreeSpeciesId::Almond:          return "Almond";
        case TreeSpeciesId::Fig:             return "Fig";
        case TreeSpeciesId::Eucalyptus:      return "Eucalyptus";
        case TreeSpeciesId::Beech:           return "European Beech";
        case TreeSpeciesId::Ash:             return "European Ash";
        case TreeSpeciesId::Sycamore:        return "European Sycamore";
        case TreeSpeciesId::Linden:          return "European Linden";
        case TreeSpeciesId::Banana:          return "Banana Plant";
        case TreeSpeciesId::CanaryLaurel:    return "Canary Laurel";
        case TreeSpeciesId::MadeiraMahogany: return "Madeira Mahogany";
        case TreeSpeciesId::MadeiraTil:      return "Madeira Til";
        case TreeSpeciesId::MadeiraHeather:  return "Madeira Heather";
        case TreeSpeciesId::MadeiraJuniper:  return "Madeira Juniper";
        case TreeSpeciesId::Count:           return "?";
        default:                             return "?";
    }
}

inline const char* treeSpeciesLatinName(TreeSpeciesId id) {
    switch (id) {
        case TreeSpeciesId::CorkOak:         return "Quercus suber";
        case TreeSpeciesId::HolmOak:         return "Quercus ilex";
        case TreeSpeciesId::PedunculateOak:  return "Quercus robur";
        case TreeSpeciesId::MaritimePine:    return "Pinus pinaster";
        case TreeSpeciesId::StonePine:       return "Pinus pinea";
        case TreeSpeciesId::Cypress:         return "Cupressus sempervirens";
        case TreeSpeciesId::Willow:          return "Salix alba";
        case TreeSpeciesId::Birch:           return "Betula pendula";
        case TreeSpeciesId::Poplar:          return "Populus nigra";
        case TreeSpeciesId::Olive:           return "Olea europaea";
        case TreeSpeciesId::GenericBroadleaf:return "Broadleaf archetype";
        case TreeSpeciesId::GenericConifer:  return "Conifer archetype";
        case TreeSpeciesId::GenericShrub:    return "Shrub archetype";
        case TreeSpeciesId::StrawberryTree:  return "Arbutus unedo";
        case TreeSpeciesId::PortugueseOak:   return "Quercus faginea";
        case TreeSpeciesId::Chestnut:        return "Castanea sativa";
        case TreeSpeciesId::Carob:           return "Ceratonia siliqua";
        case TreeSpeciesId::Almond:          return "Prunus dulcis";
        case TreeSpeciesId::Fig:             return "Ficus carica";
        case TreeSpeciesId::Eucalyptus:      return "Eucalyptus globulus";
        case TreeSpeciesId::Beech:           return "Fagus sylvatica";
        case TreeSpeciesId::Ash:             return "Fraxinus excelsior";
        case TreeSpeciesId::Sycamore:        return "Acer pseudoplatanus";
        case TreeSpeciesId::Linden:          return "Tilia europaea";
        case TreeSpeciesId::Banana:          return "Musa acuminata";
        case TreeSpeciesId::CanaryLaurel:    return "Laurus novocanariensis";
        case TreeSpeciesId::MadeiraMahogany: return "Persea indica";
        case TreeSpeciesId::MadeiraTil:      return "Ocotea foetens";
        case TreeSpeciesId::MadeiraHeather:  return "Erica arborea";
        case TreeSpeciesId::MadeiraJuniper:  return "Juniperus cedrus";
        case TreeSpeciesId::Count:           return "?";
        default:                             return "?";
    }
}

inline const char* treeSpeciesSlug(TreeSpeciesId id) {
    switch (id) {
        case TreeSpeciesId::CorkOak:         return "cork-oak";
        case TreeSpeciesId::HolmOak:         return "holm-oak";
        case TreeSpeciesId::PedunculateOak:  return "english-oak";
        case TreeSpeciesId::MaritimePine:    return "maritime-pine";
        case TreeSpeciesId::StonePine:       return "stone-pine";
        case TreeSpeciesId::Cypress:         return "cypress";
        case TreeSpeciesId::Willow:          return "white-willow";
        case TreeSpeciesId::Birch:           return "silver-birch";
        case TreeSpeciesId::Poplar:          return "black-poplar";
        case TreeSpeciesId::Olive:           return "olive";
        case TreeSpeciesId::GenericBroadleaf:return "generic-broadleaf";
        case TreeSpeciesId::GenericConifer:  return "generic-conifer";
        case TreeSpeciesId::GenericShrub:    return "generic-shrub";
        case TreeSpeciesId::StrawberryTree:  return "strawberry-tree";
        case TreeSpeciesId::PortugueseOak:   return "portuguese-oak";
        case TreeSpeciesId::Chestnut:        return "chestnut";
        case TreeSpeciesId::Carob:           return "carob";
        case TreeSpeciesId::Almond:          return "almond";
        case TreeSpeciesId::Fig:             return "fig";
        case TreeSpeciesId::Eucalyptus:      return "eucalyptus";
        case TreeSpeciesId::Beech:           return "european-beech";
        case TreeSpeciesId::Ash:             return "european-ash";
        case TreeSpeciesId::Sycamore:        return "european-sycamore";
        case TreeSpeciesId::Linden:          return "european-linden";
        case TreeSpeciesId::Banana:          return "banana-plant";
        case TreeSpeciesId::CanaryLaurel:    return "canary-laurel";
        case TreeSpeciesId::MadeiraMahogany: return "madeira-mahogany";
        case TreeSpeciesId::MadeiraTil:      return "madeira-til";
        case TreeSpeciesId::MadeiraHeather:  return "madeira-heather";
        case TreeSpeciesId::MadeiraJuniper:  return "madeira-juniper";
        case TreeSpeciesId::Count:           return "?";
        default:                             return "?";
    }
}

} // namespace tree
