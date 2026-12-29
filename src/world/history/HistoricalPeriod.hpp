#pragma once

#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/history/HistoricalDateRange.hpp"
#include "src/world/history/HistoricalEvidence.hpp"

// Historical period, regionally scoped and allowed to overlap others.
struct HistoricalPeriod {
    std::string id;
    std::string name;
    std::string description;
    HistoricalDateRange dateRange;
    std::vector<std::string> regionIds;
    std::vector<std::string> predecessorIds;
    std::vector<std::string> successorIds;
    std::string transitionNote;
    HistoricalEvidence evidence;

    bool valid() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
