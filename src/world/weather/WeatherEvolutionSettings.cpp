#include "src/world/weather/WeatherEvolutionSettings.hpp"

#include <algorithm>
#include <cmath>

void WeatherEvolutionSettings::sanitize() {
    int modeIndex = static_cast<int>(mode);
    if (modeIndex < 0 || modeIndex >= kWeatherEvolutionModeCount) {
        mode = WeatherEvolutionMode::Disabled;
    }
    timeScale = std::clamp(timeScale, 0.0f, 20.0f);
    fixedStepSeconds = std::clamp(fixedStepSeconds, 0.05f, 2.0f);
    maxSubSteps = std::clamp(maxSubSteps, 1, 128);
    humidity = std::clamp(humidity, 0.0f, 1.0f);
    temperatureOffsetC = std::clamp(temperatureOffsetC, -20.0f, 20.0f);
    pressureOffsetHpa = std::clamp(pressureOffsetHpa, -80.0f, 80.0f);
    stability = std::clamp(stability, 0.0f, 1.0f);
    verticalMotion = std::clamp(verticalMotion, -1.0f, 1.0f);
    convectiveActivity = std::clamp(convectiveActivity, 0.0f, 1.5f);
    windShear = std::clamp(windShear, 0.0f, 1.5f);
    cloudFormationRate = std::clamp(cloudFormationRate, 0.1f, 4.0f);
    cloudGrowthRate = std::clamp(cloudGrowthRate, 0.1f, 4.0f);
    cloudDissipationRate = std::clamp(cloudDissipationRate, 0.1f, 4.0f);
    precipitationPotential = std::clamp(precipitationPotential, 0.0f, 1.0f);
    stormDevelopment = std::clamp(stormDevelopment, 0.0f, 1.0f);
    frontDirectionDeg = std::fmod(frontDirectionDeg, 360.0f);
    if (frontDirectionDeg < 0.0f) frontDirectionDeg += 360.0f;
    frontSpeedKmh = std::clamp(frontSpeedKmh, 0.0f, 150.0f);
    frontWidthKm = std::clamp(frontWidthKm, 10.0f, 600.0f);
    frontStrength = std::clamp(frontStrength, 0.0f, 1.0f);
    frontInitialPositionKm = std::clamp(frontInitialPositionKm, -5000.0f, 5000.0f);
    stormInitialStrength = std::clamp(stormInitialStrength, 0.0f, 1.0f);
    stormRadiusKm = std::clamp(stormRadiusKm, 20.0f, 800.0f);
}
