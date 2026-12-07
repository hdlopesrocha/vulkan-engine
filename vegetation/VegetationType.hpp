#pragma once

#include <cstdint>

// Vegetation kinds used by the material compatibility rules. New kinds can be
// added without touching the material library: only the rule table and the
// consumer that spawns them need to know the new type.
enum class VegetationType : uint32_t {
    Grass = 0,
    WildGrass,
    GroundPlant,
    Bush,
    Fern,
    Tree,
    Moss,
    Count,
};

inline const char* vegetationTypeName(VegetationType type) {
    switch (type) {
        case VegetationType::Grass: return "Grass";
        case VegetationType::WildGrass: return "Wild Grass";
        case VegetationType::GroundPlant: return "Ground Plant";
        case VegetationType::Bush: return "Bush";
        case VegetationType::Fern: return "Fern";
        case VegetationType::Tree: return "Tree";
        case VegetationType::Moss: return "Moss";
        default: return "Unknown";
    }
}
