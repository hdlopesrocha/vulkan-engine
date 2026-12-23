#pragma once

#include <cstdint>

#include <glm/glm.hpp>

#include "src/core/settings/FoliageLeafType.hpp"
#include "src/world/trees/species/TreeSpeciesId.hpp"

// Tree families supported by the scene's procedural tree catalogue. The
// family selects the atlas cell pair; a per-tree override can still pin one
// exact cell.
namespace foliage {

enum class TreeFamily : int {
    CorkOak = 0,
    Eucalyptus = 1,
    Pine = 2,
    Count = 3,
};

// Base/variant pair for the family. The variant seed lets the builder pick
// the left/right source leaf deterministically without changing the family.
inline LeafType leafTypeForFamily(TreeFamily family, std::uint32_t variantSeed = 0u) {
    const int variant = static_cast<int>(variantSeed & 1u);
    const int cell = static_cast<int>(family) * 2 + variant;
    return leafTypeFromCell(cell);
}

// Multiplicative leaf tint applied on top of the atlas colour. Kept close to
// white: the atlas already carries the photographed albedo, and the scene's
// weathering system can still recolour it through the shared foliage tint.
inline glm::vec3 defaultFamilyTint(TreeFamily family) {
    switch (family) {
        case TreeFamily::CorkOak:    return glm::vec3(1.00f, 1.04f, 0.92f);
        case TreeFamily::Eucalyptus: return glm::vec3(0.92f, 1.02f, 1.00f);
        case TreeFamily::Pine:       return glm::vec3(0.86f, 0.98f, 0.88f);
        default:                     return glm::vec3(1.0f);
    }
}

// Maps a species profile to one of the three existing leaf-atlas families.
// Broadleaf oaks/olive/willow/birch/poplar use the cork spray pair, conifers
// use the pine needle pair, and narrow/scale foliage can use the eucalyptus
// spray pair. Callers may still override the family explicitly.
inline TreeFamily foliageFamilyForSpecies(tree::TreeSpeciesId species) {
    switch (species) {
        case tree::TreeSpeciesId::MaritimePine:
        case tree::TreeSpeciesId::StonePine:
        case tree::TreeSpeciesId::Cypress:
        case tree::TreeSpeciesId::GenericConifer:
        case tree::TreeSpeciesId::MadeiraJuniper:
            return TreeFamily::Pine;
        case tree::TreeSpeciesId::Willow:
        case tree::TreeSpeciesId::Olive:
        case tree::TreeSpeciesId::Eucalyptus:
        case tree::TreeSpeciesId::MadeiraHeather:
            return TreeFamily::Eucalyptus;
        case tree::TreeSpeciesId::CorkOak:
        case tree::TreeSpeciesId::HolmOak:
        case tree::TreeSpeciesId::PedunculateOak:
        case tree::TreeSpeciesId::Birch:
        case tree::TreeSpeciesId::Poplar:
        case tree::TreeSpeciesId::StrawberryTree:
        case tree::TreeSpeciesId::PortugueseOak:
        case tree::TreeSpeciesId::Chestnut:
        case tree::TreeSpeciesId::Carob:
        case tree::TreeSpeciesId::Almond:
        case tree::TreeSpeciesId::Fig:
        case tree::TreeSpeciesId::Beech:
        case tree::TreeSpeciesId::Ash:
        case tree::TreeSpeciesId::Sycamore:
        case tree::TreeSpeciesId::Linden:
        case tree::TreeSpeciesId::Banana:
        case tree::TreeSpeciesId::CanaryLaurel:
        case tree::TreeSpeciesId::MadeiraMahogany:
        case tree::TreeSpeciesId::MadeiraTil:
        case tree::TreeSpeciesId::GenericBroadleaf:
        case tree::TreeSpeciesId::GenericShrub:
        default:
            return TreeFamily::CorkOak;
    }
}

} // namespace foliage
