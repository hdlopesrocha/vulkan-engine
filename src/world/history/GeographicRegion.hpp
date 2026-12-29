#pragma once

#include <string>
#include "src/core/io/GeoJsonValue.hpp"

// Geographic/cultural region node. Regions nest (continent -> macro-region ->
// historical region -> region/subregion) and are independent of modern states.
struct GeographicRegion {
    std::string id;
    std::string name;
    std::string kind = "region"; // continent, macro-region, historical-region, region, subregion
    std::string parentId;
    std::string description;
    bool hasCenter = false;
    float centerLatDeg = 0.0f;
    float centerLonDeg = 0.0f;

    bool valid() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
