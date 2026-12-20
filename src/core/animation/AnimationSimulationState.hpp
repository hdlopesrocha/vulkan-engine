#pragma once

#include <cstdint>
#include <string>

#include "src/core/io/GeoJsonValue.hpp"

// Pure logical output of the fixed-step simulation at an exact step count.
// No pointer/GPU/octree data is stored; this is also what logical checkpoints
// may record to reproduce weather/water/wind state deterministically.
struct AnimationSimulationState {
    double simulationTime = 0.0;
    double fixedTimeStep = 1.0 / 30.0;
    uint64_t stepCount = 0;
    uint64_t seed = 0;

    bool weatherEnabled = true;
    std::string weatherPreset = "PartlyCloudy";
    std::string season = "Summer";
    std::string timeOfDay = "Afternoon";
    int presetIndex = 1;
    int seasonIndex = 1;
    int timeOfDayIndex = 3;

    double rain = 0.0;
    double snow = 0.0;
    double fogDensity = 4.0e-5;
    double cloudCoverage = 0.45;
    double windSpeed = 0.75;
    double windAmplitude = 16.0;
    double waterWaveAmplitude = 1.0;
    double temperatureC = 20.0;
    double dayPhase = 0.5;
    double daylight = 0.9;
    double sunElevationDeg = 45.0;
    double sunAzimuthDeg = 225.0;
    geojson::Value channels; // extra deterministic simulation channels

    AnimationSimulationState();
    double channel(const std::string& name, double fallback = 0.0) const;
    bool equals(const AnimationSimulationState& other, double epsilon = 1e-6) const;
    uint64_t contentHash() const;
    void writeJson(class JsonWriter& writer) const;
    static bool readJson(const geojson::Value& node, AnimationSimulationState& out,
                         std::string* error = nullptr);
};
