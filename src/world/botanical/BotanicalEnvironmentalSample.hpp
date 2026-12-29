#pragma once

#include "src/world/botanical/BotanicalHabitatSample.hpp"

// Coherent environmental sample coupling climate, precipitation, surface water,
// soil moisture, runoff and vegetation suitability across large worlds.
struct BotanicalEnvironmentalSample {
    float elevationMeters = 0.0f;
    float slope = 0.0f;
    float temperatureC = 17.0f;
    float precipitationMmPerYear = 650.0f;
    float precipitationIntensity = 0.5f;
    float seasonalPrecipVariation = 0.35f;
    float cloudCover = 0.35f;
    float solarExposure = 0.75f;
    float surfaceWaterFraction = 0.0f;
    float waterProximity = 0.0f;
    float runoff = 0.0f;
    float soilDepth = 0.65f;
    float soilFertility = 0.50f;
    float soilMoisture = 0.45f;
    float rockCoverage = 0.15f;
    float vegetationSuitability = 0.5f;
    float droughtStress = 0.0f;

    BotanicalHabitatSample toHabitatSample() const;
};
