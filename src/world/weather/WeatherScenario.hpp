#pragma once

#include <string>

#include "src/world/weather/WeatherEvolutionSettings.hpp"

// Starting-condition scenarios for the dynamic weather/cloud evolution layer.
// Each scenario establishes initial atmospheric conditions and systems; it does
// not freeze a static visual look. The simulation continues to evolve.
enum class WeatherScenario : int {
    ClearConditions = 0,
    FairWeatherCumulus,
    Overcast,
    IncomingColdFront,
    WarmAndHumid,
    DevelopingThunderstorms,
    MatureThunderstorm,
    WidespreadRain,
    ClearingAfterRain,
    Count
};

inline constexpr int kWeatherScenarioCount =
    static_cast<int>(WeatherScenario::Count);

extern const char* const kWeatherScenarioNames[kWeatherScenarioCount];
const char* weatherScenarioName(WeatherScenario scenario);
const char* weatherScenarioDisplayName(WeatherScenario scenario);
bool weatherScenarioFromString(const std::string& text, WeatherScenario& out);
void applyWeatherScenario(WeatherScenario scenario,
                          WeatherEvolutionSettings& settings);
