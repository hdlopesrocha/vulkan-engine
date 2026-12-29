#pragma once

#include "src/core/io/GeoJsonValue.hpp"

// Inclusive signed year interval used by the historical database. Negative
// years are BCE; year 0 is allowed as an approximate astronomical boundary.
// An open end means "continuing to the present/future".
struct HistoricalDateRange {
    int fromYear = 0;
    int toYear = 0;
    bool openEnded = false;
    bool approximateStart = false;
    bool approximateEnd = false;

    bool valid() const;
    bool contains(int year) const;
    bool overlaps(const HistoricalDateRange& other) const;

    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
