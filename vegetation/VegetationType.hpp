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
