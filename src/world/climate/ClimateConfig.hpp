#pragma once

#include <cstdint>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/climate/ClimatePreset.hpp"
#include "src/world/climate/ClimateSeason.hpp"
#include "src/world/climate/ClimateWeatherState.hpp"

// Scene-local deterministic spatial climate configuration. Disabled by
// default so existing Open World scenes keep exact legacy behavior. All
// values are procedural approximations with explicit units/ranges, not real
// meteorological predictions. Serialized as terrainConfiguration.climate.
struct ClimateConfig {
    bool enabled = false;
    std::uint32_t seed = 0x434C494Du;
    ClimatePreset preset = ClimatePreset::Temperate;

    // World-space grid resolution for the baked terrain-aware field.
    float resolutionMeters = 64.0f;

    // Regional climate controls.
    float latitudeDegrees = 45.0f;       // signed, +north / -south, [-90, 90]
    float baseTemperatureC = 12.0f;      // annual sea-level reference, °C
    float seasonalTemperatureAmplitudeC = 10.0f;
    float temperatureOffsetC = 0.0f;     // runtime/UI temperature offset
    float lapseRateCPerKm = 6.5f;
    float precipitationMmPerYear = 950.0f;
    float precipitationIntensity = 1.0f; // multiplier on precipitation
    float orographicStrength = 1.0f;
    float rainShadowStrength = 0.75f;
    // Fractional precipitation increase per km of elevation above water level.
    float elevationPrecipitationGain = 0.25f;
    float regionalMoisture = 0.58f;      // [0,1]
    float humidityBaseline = 0.65f;      // [0,1]
    float seasonalPrecipitationAmplitude = 0.20f; // fraction of mean

    // Prevailing wind: direction air travels toward, degrees clockwise from
    // +Z in world XZ (0 = +Z, 90 = +X); dir = (sin, cos).
    float prevailingWindDirectionDeg = 250.0f;
    float windIntensity = 6.0f;          // mean m/s at fully exposed terrain
    float gustStrength = 0.35f;          // fractional deterministic gust variation
    float windShelterStrength = 0.65f;   // [0,1] terrain shelter influence

    // Atmosphere / radiation / surface controls.
    float cloudCoverage = 0.45f;         // [0,1]
    float solarExposureStrength = 0.60f; // influence on aspect temperature/melt
    float waterMoistureInfluence = 0.35f;
    float snowAccumulation = 1.0f;       // multiplier on cold snow depth
    float snowMelt = 1.0f;               // multiplier on snowmelt rate
    float snowlineOffsetMeters = 0.0f;   // positive raises snowline
    float hydrologyInfluence = 0.65f;    // runoff/snowmelt input strength

    // Seasonal state (continuous transition: season + seasonTransition).
    ClimateSeason season = ClimateSeason::Summer;
    float seasonTransition = 0.0f;       // [0,1] toward next season

    // Weather state and transition timing (existing WeatherSystem blends look).
    ClimateWeatherState weatherState = ClimateWeatherState::Clear;
    float weatherTransitionSeconds = 2.5f;

    // Clamps/repairs numeric fields; idempotent.
    void sanitize();

    // Continuous season position [0,4): 0 Spring, 1 Summer, 2 Autumn, 3 Winter.
    float seasonPosition() const;

    // Scene terrainConfiguration `climate` object codec.
    void fromJson(const geojson::Value& node);
    geojson::Value toJson() const;
};
