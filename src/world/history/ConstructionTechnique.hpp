#pragma once

#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/history/HistoricalEvidence.hpp"
#include "src/world/history/RegionDateApplicability.hpp"

// Masonry/timber/earth/roofing/vaulting construction method.
struct ConstructionTechnique {
    std::string id;
    std::string name;
    std::string category;
    std::string description;
    std::vector<std::string> materialIds;
    std::vector<RegionDateApplicability> availability;
    HistoricalEvidence evidence;

    bool valid() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
