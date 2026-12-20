#pragma once

#include <cstdint>
#include <string>

#include "src/core/io/GeoJsonValue.hpp"

// Deterministic simulation timeline configuration (weather/wind/water/cloud/
// fog/snow/day-night and fixed-step playback). All dynamic systems derive from
// animation time/fixed steps instead of interactive frame rate.
class AnimationSimulationConfig {
public:
    double fixedTimeStep = 0.0; // 0 = derive from project frame duration
    uint64_t seed = 0;
    bool deterministic = true;
    bool checkpointsEnabled = true;
    geojson::Value weather;
    geojson::Value wind;
    geojson::Value water;
    geojson::Value clouds;
    geojson::Value fog;
    geojson::Value snow;
    geojson::Value dayNight;
    geojson::Value particles;

    AnimationSimulationConfig();
    double effectiveFixedTimeStep(double frameDurationSeconds) const;
    bool validate(std::string* error = nullptr) const;
    uint64_t contentHash() const;
    void writeJson(class JsonWriter& writer) const;
    static bool readJson(const geojson::Value& node, AnimationSimulationConfig& out,
                         std::string* error = nullptr);
};
