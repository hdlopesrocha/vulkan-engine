#pragma once

#include <glm/glm.hpp>

#include "src/world/climate/ClimateWeatherState.hpp"

// World-space climate sample at one XZ position and query state. All values
// are deterministic procedural approximations; precipitation/snow depth are
// potentials/meters from this model, not measured meteorology.
struct ClimateSample {
    bool valid = false;
    float elevationMeters = 0.0f;
    float slope = 0.0f;
    glm::vec3 normal{0.0f, 1.0f, 0.0f};

    float seasonPosition = 1.0f;
    ClimateWeatherState weatherState = ClimateWeatherState::Clear;
    float meanTemperatureC = 0.0f;
    float seasonalTemperatureOffsetC = 0.0f;
    float temperatureC = 0.0f;

    float precipitationMmPerYear = 0.0f;
    float precipitationMmPerHour = 0.0f;
    float precipitationRelative = 0.0f;
    float orographicFactor = 1.0f;
    float windwardFactor = 0.5f;
    float rainShadow = 0.0f;

    float relativeHumidity = 0.0f;
    float moistureAvailability = 0.0f;
    float soilMoisture = 0.0f;
    float surfaceWetness = 0.0f;
    float cloudCoverage = 0.0f;

    float windDirectionDeg = 0.0f;
    glm::vec2 windDirectionXZ{0.0f, 1.0f};
    float windSpeedMps = 0.0f;
    float windGustMps = 0.0f;
    float windExposure = 0.0f;

    float solarExposure = 0.0f;

    float snowProbability = 0.0f;
    float snowlineElevationMeters = 0.0f;
    float snowAccumulationMeters = 0.0f;
    float snowCoverage = 0.0f;
    float snowMeltRate = 0.0f;
    float freezingFraction = 0.0f;

    float rainfallRunoff = 0.0f;
    float snowmeltRunoff = 0.0f;
    float seasonalVegetationFactor = 1.0f;
};
