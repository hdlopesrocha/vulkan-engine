#pragma once

#include <string>

#include "src/world/weather/AuroraType.hpp"
#include "src/world/weather/SolarPosition.hpp"
#include "src/world/weather/WeatherPreset.hpp"
#include "src/world/weather/WeatherState.hpp"

// Derived climate/meteorology/astronomy/aurora snapshot at one simulated
// instant. WeatherSystem converts `state` into live targets while the UI and
// tests read the scalar readouts.
struct WeatherClimateSnapshot {
    int year = 2026;
    int month = 1;
    int day = 1;
    double hour = 12.0;
    double dayOfYear = 0.0;

    std::string phaseName;
    std::string phaseType;

    weather::Preset preset = weather::Preset::PartlyCloudy;
    std::string activeWeatherEvent;
    float weatherEventIntensity = 0.0f;
    double weatherRemainingSeconds = 0.0;
    double eventRemainingSeconds = 0.0;

    float temperatureC = 20.0f;
    float minTemperatureC = 15.0f;
    float maxTemperatureC = 25.0f;
    float relativeHumidity = 0.60f;
    float windSpeedMps = 4.0f;
    float windGustMps = 5.0f;
    float windDirectionDeg = 0.0f;
    float precipitationMmPerHour = 0.0f;
    float precipitationIntensity = 0.0f;
    float rainIntensity = 0.0f;
    float snowIntensity = 0.0f;
    float cloudCoverage = 0.40f;
    float visibilityKm = 20.0f;
    bool lightningActive = false;
    float lightningFlash = 0.0f;

    SolarPosition solar;
    double moonAzimuthDeg = 0.0;
    double moonElevationDeg = 0.0;
    double moonPhaseDeg = 0.0;
    double moonIllumination = 0.0;

    bool auroraEventActive = false;
    float auroraSuitability = 0.0f;
    float auroraGeomagneticActivity = 0.0f;
    float auroraEventIntensity = 0.0f;
    float auroraVisibility = 0.0f;
    float auroraIntensity = 0.0f;
    float auroraProbability = 0.0f;
    AuroraType auroraType = AuroraType::Ifs;

    weather::State state;
};
