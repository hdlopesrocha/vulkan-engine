#pragma once

#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/history/HistoricalDateRange.hpp"
#include "src/world/history/HistoricalEvidence.hpp"

// Documented real-world reference site/building/garden/landscape.
struct HistoricalExample {
    std::string id;
    std::string name;
    std::string locationName;
    std::string regionId;
    HistoricalDateRange dateRange;
    std::vector<std::string> styleIds;
    std::string typologyId;
    std::string gardenTraditionId;
    std::string agriculturalSystemId;
    std::vector<std::string> cultureIds;
    std::string significance;
    std::string heritageStatus;
    std::vector<std::string> sourceRefs;
    HistoricalEvidence evidence;

    bool valid() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
