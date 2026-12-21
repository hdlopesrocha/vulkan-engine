#pragma once

#include <string>

#include "src/core/io/GeoJsonValue.hpp"

// Typed reference from a `.vkscene` document to an external `.vkweather`
// climate profile. The weather document is never duplicated inside the scene.
struct WeatherProfileReference {
    std::string path = "../weather/mediterranean.vkweather";
    std::string profileId = "mediterranean";
    bool enabled = true;
    bool autoAdvance = true;

    static WeatherProfileReference mediterraneanDefault();
    bool validate(std::string* error = nullptr) const;
    geojson::Value toJson() const;
    static bool fromJson(const geojson::Value& node,
                         WeatherProfileReference& out,
                         std::string* error = nullptr);
};
