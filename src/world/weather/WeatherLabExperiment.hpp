#pragma once

#include <string>
#include <vector>

#include "src/world/weather/WeatherEvolutionSettings.hpp"
#include "src/world/weather/WeatherEvolutionState.hpp"
#include "src/world/weather/WeatherRegion.hpp"

// Captured Weather Laboratory experiment configuration for comparison.
struct WeatherLabExperiment {
    bool valid = false;
    std::string name;
    WeatherEvolutionSettings settings;
    WeatherEvolutionState state;
    std::vector<WeatherRegion> regions;
};
