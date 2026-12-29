#pragma once

#include <string>
#include "src/core/io/GeoJsonValue.hpp"

struct HistoricalSource {
    std::string id;
    std::string title;
    std::string author;
    int year = 0;
    std::string type;
    std::string url;
    std::string notes;

    bool valid() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
