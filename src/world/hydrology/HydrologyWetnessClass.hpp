#pragma once

#include <cstdint>

// Static terrain-derived wetness classes (not live seasonal water simulation):
// OpenWater is mapped lake/river/base sea water; Wetland is high continuous
// wetland suitability near water/low slope; FloodProne is high flood
// susceptibility; MoistRiparian is moist ground near channels/lakes; Dry is
// ordinary upland. These are deterministic approximations for placement/debug
// and leave live seasonal/precipitation simulation to future phases.
enum class HydrologyWetnessClass : std::uint8_t {
    Dry = 0,
    MoistRiparian = 1,
    FloodProne = 2,
    Wetland = 3,
    OpenWater = 4,
    Count
};

const char* hydrologyWetnessClassName(HydrologyWetnessClass value);
