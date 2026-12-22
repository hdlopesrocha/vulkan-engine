#pragma once

#include <string>

#include "src/core/io/GeoJsonValue.hpp"

// Typed reference from a `.vkscene` document to an external `.vkweather`
// climate profile. The weather document is never duplicated inside the scene.
// Returns the configured default weather profile reference fields from the
// active `.vksettings` document (fallback: Mediterranean).
std::string defaultWeatherProfilePath();
std::string defaultWeatherProfileId();

struct WeatherProfileReference {
    std::string path = defaultWeatherProfilePath();
    std::string profileId = defaultWeatherProfileId();
    bool enabled = true;
    bool autoAdvance = true;

    static WeatherProfileReference mediterraneanDefault();
    bool validate(std::string* error = nullptr) const;
    geojson::Value toJson() const;
    static bool fromJson(const geojson::Value& node,
                         WeatherProfileReference& out,
                         std::string* error = nullptr);
};
