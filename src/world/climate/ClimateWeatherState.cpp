#include "src/world/climate/ClimateWeatherState.hpp"

namespace {
bool equalIgnoreCase(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        unsigned char ca = static_cast<unsigned char>(*a);
        unsigned char cb = static_cast<unsigned char>(*b);
        if (ca >= 'A' && ca <= 'Z') ca = static_cast<unsigned char>(ca + 32);
        if (cb >= 'A' && cb <= 'Z') cb = static_cast<unsigned char>(cb + 32);
        if (ca != cb) return false;
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}
} // namespace

ClimateWeatherState climateWeatherStateFromName(const char* name) {
    if (!name) return ClimateWeatherState::Clear;
    for (int i = 0; i < kClimateWeatherStateCount; ++i) {
        if (equalIgnoreCase(name, kClimateWeatherStateNames[i]))
            return static_cast<ClimateWeatherState>(i);
    }
    if (equalIgnoreCase(name, "sunny")) return ClimateWeatherState::Clear;
    if (equalIgnoreCase(name, "partly-cloudy") ||
        equalIgnoreCase(name, "partlycloudy"))
        return ClimateWeatherState::Cloudy;
    if (equalIgnoreCase(name, "rainy")) return ClimateWeatherState::Rain;
    if (equalIgnoreCase(name, "heavy-rain") ||
        equalIgnoreCase(name, "heavyrain"))
        return ClimateWeatherState::HeavyRain;
    if (equalIgnoreCase(name, "foggy")) return ClimateWeatherState::Fog;
    if (equalIgnoreCase(name, "snowy")) return ClimateWeatherState::Snow;
    if (equalIgnoreCase(name, "thunderstorm"))
        return ClimateWeatherState::Storm;
    return ClimateWeatherState::Clear;
}

const char* climateWeatherStateName(ClimateWeatherState state) {
    const int index = static_cast<int>(state);
    if (index < 0 || index >= kClimateWeatherStateCount)
        return kClimateWeatherStateNames[0];
    return kClimateWeatherStateNames[index];
}
