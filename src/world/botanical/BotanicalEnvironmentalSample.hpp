#pragma once

#include <cstdint>

#include "src/world/botanical/BotanicalHabitatSample.hpp"
#include "src/world/botanical/BotanicalSoilType.hpp"

// Coherent environmental sample coupling climate, precipitation,
// evapotranspiration, surface hydrology, soil moisture/drainage and vegetation
// suitability across large worlds. All scalar fractions are bounded [0,1]
// unless documented otherwise. The struct is a compact value type: plants
// sample it by reference/region instead of duplicating environmental state.
struct BotanicalEnvironmentalSample {
    // Terrain / coordinate frame.
    float elevationMeters = 0.0f;
    float slope = 0.0f;
    float aspectRadians = 0.0f; // downslope azimuth from +X toward +Z [0, 2pi)
    float aspectDegrees = 0.0f;

    // Atmosphere / climate.
    float seasonProgress = 0.35f;
    float temperatureC = 17.0f;
    float meanTemperatureC = 17.0f;
    float seasonalTemperatureOffsetC = 0.0f;
    float precipitationMmPerYear = 650.0f;
    float precipitationIntensity = 0.5f;
    float seasonalPrecipitationFactor = 1.0f;
    float seasonalPrecipVariation = 0.35f;
    float orographicFactor = 1.0f;
    float windwardFactor = 0.5f;
    float rainShadow = 0.0f;
    float humidity = 0.55f;
    float cloudCover = 0.35f;
    float solarExposure = 0.75f;
    float windSpeedMps = 6.0f;
    float windExposure = 0.40f;
    float snowCoverage = 0.0f;

    // Surface hydrology (lightweight deterministic field or existing
    // HydrologyField/ClimateField values through the adapters).
    float surfaceWaterFraction = 0.0f; // all open water incl. lakes/wetlands
    float lakeFraction = 0.0f;
    float wetlandFraction = 0.0f;
    float waterProximity = 0.0f;
    float runoff = 0.0f; // normalized excess-precipitation runoff proxy
    float flowAccumulation = 0.0f; // normalized contributing-area proxy
    float drainageDirectionX = 0.0f;
    float drainageDirectionZ = 1.0f;
    std::uint32_t watershedId = 0u;
    std::uint8_t streamOrder = 0u;
    float riverStrength = 0.0f;

    // Soil / ground.
    BotanicalSoilType soilType = BotanicalSoilType::Loam;
    float soilDepth = 0.65f;
    float soilFertility = 0.50f;
    float soilMoisture = 0.45f;
    float soilRetention = 0.55f;
    float soilDrainage = 0.55f;
    float soilInfiltration = 0.54f;
    float rockCoverage = 0.15f;

    // Seasonal response, vegetation suitability and bounded disturbances.
    float seasonalMoistureFactor = 1.0f;
    float vegetationSuitability = 0.5f;
    float droughtStress = 0.0f;
    float floodStress = 0.0f;
    float saturationStress = 0.0f;
    float waterScarcityStress = 0.0f;
    float windStress = 0.0f;
    float disturbanceStress = 0.0f;

    BotanicalHabitatSample toHabitatSample() const;
};
