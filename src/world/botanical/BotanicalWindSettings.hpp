#pragma once

#include <glm/glm.hpp>

// Deterministic wind/weather inputs for the spatially coherent vegetation wind
// field. Direction is a normalized XZ vector; speeds are relative scene units.
struct BotanicalWindSettings {
    glm::vec2 direction{1.0f, 0.0f};
    float speed = 1.0f;
    float gustStrength = 0.35f;
    float gustFrequency = 0.35f;
    float gustWavelength = 22.0f;
    float turbulence = 0.25f;
    float turbulenceScale = 0.10f;
    float frequency = 0.9f;
    float shelter = 0.0f;          // 0 exposed .. 1 fully sheltered
    float rain = 0.0f;
    float wetness = 0.0f;
    float temperatureC = 18.0f;
    float stormFactor = 0.0f;      // 0 calm .. 1 storm
    float seasonalLeafDensity = 1.0f;
    float canopyCoverage = 0.0f;   // local canopy cover for attenuation
};

BotanicalWindSettings botanicalWindFromWeather(glm::vec2 direction, float speed,
                                               float gustStrength, float rain,
                                               float temperatureC,
                                               float stormFactor);
bool botanicalWindSettingsValid(const BotanicalWindSettings& settings);
