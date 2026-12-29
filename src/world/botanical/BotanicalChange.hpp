#pragma once

#include <cstdint>

// Coarse change classes used by the botanical layer invalidation matrix.
// Material changes are deliberately separated from geometry changes so a
// palette/bark/leaf-material edit never rebuilds branch, root or foliage
// topology.
enum class BotanicalChange : std::uint8_t {
    Geometry = 0,
    Material,
    ConfigurationVersion,
    Seed,
    EnableState,
    Season,
    Maturity,
    Environment,
    Damage,
    Species
};
