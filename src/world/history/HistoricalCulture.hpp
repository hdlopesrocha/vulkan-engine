#pragma once

#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/history/HistoricalEvidence.hpp"

// Civilisation, culture, people, religious tradition or order.
struct HistoricalCulture {
    std::string id;
    std::string name;
    std::string kind = "culture";
    std::string description;
    std::vector<std::string> regionIds;
    std::vector<std::string> periodIds;
    std::vector<std::string> styleIds;
    std::vector<std::string> agriculturalSystemIds;
    std::vector<std::string> gardenTraditionIds;
    std::vector<std::string> cropIds;
    std::vector<std::string> influencedByIds;
    std::vector<std::string> influencesIds;
    std::string notes;
    HistoricalEvidence evidence;

    bool valid() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
