#pragma once

// Diagnostic atmospheric sample at a world position/altitude, composed from
// the live WeatherEvolutionState plus authored WeatherLabModel regions.
struct WeatherLabSample {
    float altitudeM = 0.0f;
    float temperatureC = 15.0f;
    float humidity = 0.5f;
    float pressureHpa = 1013.0f;
    float windSpeed = 0.0f;
    float windDirDeg = 0.0f;
    float verticalMotion = 0.0f;
    float stability = 0.5f;
    float convection = 0.0f;
    float cloudCoverage = 0.0f;
    float cloudDevelopment = 0.0f;
    float precipitationPotential = 0.0f;
    float precipitationRate = 0.0f;
    float stormIntensity = 0.0f;
    float surfaceWetness = 0.0f;
    float visibilityKm = 30.0f;
    float fogDensity = 0.0f;
    float frontInfluence = 0.0f;
    float stormInfluence = 0.0f;
};
