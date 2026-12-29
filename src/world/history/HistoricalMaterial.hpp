#pragma once

#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/history/HistoricalEvidence.hpp"
#include "src/world/history/RegionDateApplicability.hpp"

// Regionally/chronologically available building material (rendering-agnostic).
struct HistoricalMaterial {
    std::string id;
    std::string name;
    std::string category;
    std::string description;
    std::vector<std::string> appearanceHints;
    std::vector<RegionDateApplicability> availability;
    HistoricalEvidence evidence;

    bool valid() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
