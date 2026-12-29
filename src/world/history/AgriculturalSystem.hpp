#pragma once

#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/history/HistoricalEvidence.hpp"
#include "src/world/history/RegionDateApplicability.hpp"

// Coherent agricultural land-use/production system.
struct AgriculturalSystem {
    std::string id;
    std::string name;
    std::string description;
    std::vector<std::string> regionIds;
    std::vector<std::string> periodIds;
    std::vector<std::string> cultureIds;
    std::vector<std::string> cropIds;
    std::vector<std::string> practiceIds;
    std::vector<std::string> rotationPatterns;
    std::vector<std::string> fieldLayouts;
    std::vector<std::string> irrigationMethods;
    std::vector<std::string> livestock;
    std::vector<std::string> ruralTypologyIds;
    std::vector<RegionDateApplicability> applicability;
    std::vector<std::string> exampleIds;
    HistoricalEvidence evidence;

    bool valid() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
