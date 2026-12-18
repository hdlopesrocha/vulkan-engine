#pragma once

#include <cstddef>

namespace tree {

// Species identity for the data-driven procedural tree framework. The ten
// named species are initial procedural archetypes, followed by generic
// broadleaf, conifer and shrub profiles. Existing TreePreset paper/cork
// presets remain an independent compatibility surface.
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
    Count
};

inline constexpr std::size_t kTreeSpeciesCount =
    static_cast<std::size_t>(TreeSpeciesId::Count);

inline const char* treeSpeciesName(TreeSpeciesId id) {
    switch (id) {
        case TreeSpeciesId::CorkOak:         return "Cork Oak";
        case TreeSpeciesId::HolmOak:         return "Holm Oak";
        case TreeSpeciesId::PedunculateOak:  return "Pedunculate Oak";
        case TreeSpeciesId::MaritimePine:    return "Maritime Pine";
        case TreeSpeciesId::StonePine:       return "Stone Pine";
        case TreeSpeciesId::Cypress:         return "Cypress";
        case TreeSpeciesId::Willow:          return "Willow";
        case TreeSpeciesId::Birch:           return "Birch";
        case TreeSpeciesId::Poplar:          return "Poplar";
        case TreeSpeciesId::Olive:           return "Olive";
        case TreeSpeciesId::GenericBroadleaf:return "Generic Broadleaf";
        case TreeSpeciesId::GenericConifer:  return "Generic Conifer";
        case TreeSpeciesId::GenericShrub:    return "Generic Shrub";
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
        case TreeSpeciesId::Willow:          return "Salix";
        case TreeSpeciesId::Birch:           return "Betula";
        case TreeSpeciesId::Poplar:          return "Populus";
        case TreeSpeciesId::Olive:           return "Olea europaea";
        case TreeSpeciesId::GenericBroadleaf:return "Broadleaf archetype";
        case TreeSpeciesId::GenericConifer:  return "Conifer archetype";
        case TreeSpeciesId::GenericShrub:    return "Shrub archetype";
        default:                             return "?";
    }
}

} // namespace tree
