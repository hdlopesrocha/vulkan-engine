#pragma once

#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/history/HistoricalEvidence.hpp"
#include "src/world/history/RegionDateApplicability.hpp"

// Plant usable in designed gardens, orchards or courtyards with historical
// availability and planting roles.
struct GardenPlant {
    std::string id;
    std::string name;
    std::string category;
    std::string description;
    std::vector<std::string> uses;
    std::vector<std::string> plantingSystems;
    std::vector<RegionDateApplicability> availability;
    HistoricalEvidence evidence;

    bool valid() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
