#pragma once

#include <string>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/history/HistoricalDateRange.hpp"
#include "src/world/history/HistoricalEvidence.hpp"

// One region/time applicability entry (e.g. crop available in Minho from
// 1550, or granite masonry in Portugal from the Roman period onward).
struct RegionDateApplicability {
    std::string regionId;
    HistoricalDateRange dateRange;
    std::string periodId;
    HistoricalEvidence evidence;

    bool valid() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
