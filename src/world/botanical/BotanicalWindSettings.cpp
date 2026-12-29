#include "src/world/botanical/BotanicalWindSettings.hpp"

#include <algorithm>
#include <cmath>

BotanicalWindSettings botanicalWindFromWeather(glm::vec2 direction,
                                               float speed, float gustStrength,
                                               float rain, float temperatureC,
                                               float stormFactor) {
    BotanicalWindSettings s;
    const float len = glm::length(direction);
    s.direction = len > 1e-5f ? direction / len : glm::vec2(1.0f, 0.0f);
    s.speed = std::clamp(speed, 0.0f, 30.0f);
    s.stormFactor = std::clamp(stormFactor, 0.0f, 1.0f);
    s.gustStrength = std::clamp(gustStrength + s.stormFactor * 0.55f +
                                    std::clamp(rain, 0.0f, 1.0f) * 0.15f,
                                0.0f, 1.5f);
    s.gustFrequency = 0.30f + 0.28f * s.stormFactor;
    s.turbulence = std::clamp(0.22f + 0.35f * s.stormFactor, 0.0f, 0.9f);
    s.rain = std::clamp(rain, 0.0f, 1.0f);
    s.wetness = std::clamp(rain, 0.0f, 1.0f);
    s.temperatureC = std::isfinite(temperatureC) ? temperatureC : 18.0f;
    return s;
}

bool botanicalWindSettingsValid(const BotanicalWindSettings& s) {
    if (!std::isfinite(s.direction.x) || !std::isfinite(s.direction.y) ||
        glm::length(s.direction) < 1e-4f)
        return false;
    for (float v : {s.speed, s.gustStrength, s.gustFrequency,
                    s.gustWavelength, s.turbulence, s.turbulenceScale,
                    s.frequency, s.shelter, s.rain, s.wetness,
                    s.temperatureC, s.stormFactor, s.seasonalLeafDensity,
                    s.canopyCoverage}) {
        if (!std::isfinite(v)) return false;
    }
    return s.speed >= 0.0f && s.speed <= 60.0f && s.gustStrength >= 0.0f &&
           s.gustStrength <= 2.0f && s.gustFrequency >= 0.0f &&
           s.gustWavelength > 0.1f && s.turbulence >= 0.0f &&
           s.turbulence <= 1.5f && s.frequency > 0.0f && s.shelter >= 0.0f &&
           s.shelter <= 1.0f && s.rain >= 0.0f && s.rain <= 1.0f &&
           s.wetness >= 0.0f && s.wetness <= 1.0f && s.stormFactor >= 0.0f &&
           s.stormFactor <= 1.0f && s.seasonalLeafDensity >= 0.0f &&
           s.seasonalLeafDensity <= 1.5f && s.canopyCoverage >= 0.0f &&
           s.canopyCoverage <= 1.0f;
}
