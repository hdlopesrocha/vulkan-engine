#pragma once

#include <cstdint>

// Surface categories resolved to existing scene material indices. No new
// material mixer or texture system is introduced.
enum class LinearFeatureSurface : std::uint8_t {
    Asphalt = 0,
    Gravel,
    CompactedEarth,
    Dirt,
    Stone,
    NaturalTrail,
    Count
};

const char* linearFeatureSurfaceName(LinearFeatureSurface surface);
