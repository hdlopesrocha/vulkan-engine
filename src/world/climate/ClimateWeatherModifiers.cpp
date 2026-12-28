#include "src/world/climate/ClimateWeatherModifiers.hpp"

ClimateWeatherModifiers climateWeatherModifiers(ClimateWeatherState state) {
    ClimateWeatherModifiers m;
    switch (state) {
        case ClimateWeatherState::Clear:
            m = {0.05f, -0.28f, 0.70f, 1.00f, 0.90f, 0.05f, 1.0f};
            break;
        case ClimateWeatherState::Cloudy:
            m = {0.18f, 0.08f, 0.90f, 0.90f, 1.00f, 0.18f, 0.0f};
            break;
        case ClimateWeatherState::Overcast:
            m = {0.30f, 0.32f, 1.00f, 0.78f, 1.05f, 0.28f, -1.0f};
            break;
        case ClimateWeatherState::Rain:
            m = {1.00f, 0.44f, 1.35f, 0.65f, 0.55f, 0.78f, -2.0f};
            break;
        case ClimateWeatherState::HeavyRain:
            m = {1.85f, 0.58f, 1.65f, 0.42f, 0.30f, 1.00f, -3.0f};
            break;
        case ClimateWeatherState::Fog:
            m = {0.10f, 0.24f, 0.35f, 0.14f, 1.00f, 0.62f, -1.0f};
            break;
        case ClimateWeatherState::Snow:
            m = {0.85f, 0.48f, 1.15f, 0.48f, 1.55f, 0.42f, -5.0f};
            break;
        case ClimateWeatherState::Windy:
            m = {0.08f, -0.05f, 2.05f, 0.88f, 0.85f, 0.20f, -1.0f};
            break;
        case ClimateWeatherState::Storm:
            m = {2.10f, 0.62f, 2.35f, 0.30f, 0.50f, 1.00f, -3.5f};
            break;
        case ClimateWeatherState::Count:
        default:
            break;
    }
    return m;
}
