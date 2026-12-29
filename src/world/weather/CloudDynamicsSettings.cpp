#include "src/world/weather/CloudDynamicsSettings.hpp"

#include <algorithm>
#include <cmath>

#include "src/world/weather/WeatherEvolutionStage.hpp"

void CloudDynamicsSettings::sanitize() {
    if (!std::isfinite(time)) time = 0.0f;
    humidity = std::clamp(humidity, 0.0f, 1.0f);
    temperatureC = std::clamp(temperatureC, -80.0f, 80.0f);
    pressureHpa = std::clamp(pressureHpa, 700.0f, 1100.0f);
    stability = std::clamp(stability, 0.0f, 1.0f);
    verticalMotion = std::clamp(verticalMotion, -1.0f, 1.0f);
    convection = std::clamp(convection, 0.0f, 1.0f);
    cloudDevelopment = std::clamp(cloudDevelopment, 0.0f, 1.0f);
    cloudWater = std::clamp(cloudWater, 0.0f, 1.0f);
    precipitationPotential = std::clamp(precipitationPotential, 0.0f, 1.0f);
    precipitationRate = std::clamp(precipitationRate, 0.0f, 4.0f);
    stormIntensity = std::clamp(stormIntensity, 0.0f, 1.0f);
    windShear = std::clamp(windShear, 0.0f, 1.5f);
    float dirLen = std::sqrt(frontDirX * frontDirX + frontDirZ * frontDirZ);
    if (!(dirLen > 1.0e-4f)) {
        frontDirX = 1.0f;
        frontDirZ = 0.0f;
    } else {
        frontDirX /= dirLen;
        frontDirZ /= dirLen;
    }
    frontPositionKm = std::clamp(frontPositionKm, -10000.0f, 10000.0f);
    frontWidthKm = std::clamp(frontWidthKm, 10.0f, 600.0f);
    frontStrength = std::clamp(frontStrength, 0.0f, 1.0f);
    stormRadiusKm = std::clamp(stormRadiusKm, 20.0f, 800.0f);
    developmentStage = std::clamp(developmentStage, 0.0f,
                                  static_cast<float>(
                                      static_cast<int>(WeatherEvolutionStage::Count) - 1));
    visibilityKm = std::clamp(visibilityKm, 0.2f, 100.0f);
    surfaceWetness = std::clamp(surfaceWetness, 0.0f, 1.0f);
    evaporationPotential = std::clamp(evaporationPotential, 0.0f, 1.0f);
}
