#pragma once

#include <string>
#include <vector>

#include "src/world/weather/WeatherEvolutionSettings.hpp"
#include "src/world/weather/WeatherEvolutionState.hpp"
#include "src/world/weather/WeatherRegion.hpp"

// Named deterministic checkpoint of the Weather Laboratory: full evolution
// settings/state (including RNG and wetness fields) and authored regions.
struct WeatherLabCheckpoint {
    std::string name;
    WeatherEvolutionSettings settings;
    WeatherEvolutionState state;
    std::vector<WeatherRegion> regions;
};
