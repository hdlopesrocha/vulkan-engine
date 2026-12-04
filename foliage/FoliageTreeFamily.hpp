#pragma once

#include <cstdint>

#include <glm/glm.hpp>

#include "FoliageLeafType.hpp"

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

inline const char* treeFamilyName(TreeFamily family) {
    switch (family) {
        case TreeFamily::CorkOak:    return "Cork oak";
        case TreeFamily::Eucalyptus: return "Eucalyptus";
        case TreeFamily::Pine:       return "Pine";
        default:                     return "?";
    }
}

inline bool isValidTreeFamily(int family) {
    return family >= 0 && family < static_cast<int>(TreeFamily::Count);
}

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

} // namespace foliage
