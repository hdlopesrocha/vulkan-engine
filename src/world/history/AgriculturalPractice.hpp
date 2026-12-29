#pragma once

#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/history/HistoricalEvidence.hpp"
#include "src/world/history/RegionDateApplicability.hpp"

// Farming/processing/grazing practice.
struct AgriculturalPractice {
    std::string id;
    std::string name;
    std::string category;
    std::string description;
    std::vector<RegionDateApplicability> availability;
    HistoricalEvidence evidence;

    bool valid() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
