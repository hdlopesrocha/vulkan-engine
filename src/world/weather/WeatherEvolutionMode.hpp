#pragma once

#include <string>

// Interaction mode for the dynamic weather/cloud evolution layer.
//   Disabled      = evolution off (legacy weather path, no shader modulation)
//   Natural       = conditions evolve automatically from the authored boundary
//                   conditions, simulation clock and weather forcing
//   Assisted      = same evolution plus user interventions/overrides on the
//                   boundary conditions and systems (Phase 7 Weather Lab)
//   DirectOverride = force atmospheric/visual conditions for controlled
//                   experiments/debugging; explicit and reversible
enum class WeatherEvolutionMode : int {
    Disabled = 0,
    Natural = 1,
    Assisted = 2,
    DirectOverride = 3,
    Count
};

inline constexpr int kWeatherEvolutionModeCount =
    static_cast<int>(WeatherEvolutionMode::Count);

const char* weatherEvolutionModeName(WeatherEvolutionMode mode);
const char* weatherEvolutionModeDisplayName(WeatherEvolutionMode mode);
bool weatherEvolutionModeFromString(const std::string& text,
                                    WeatherEvolutionMode& out);
