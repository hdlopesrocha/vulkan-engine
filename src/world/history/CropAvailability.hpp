#pragma once

#include <string>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/history/EvidenceLevel.hpp"
#include "src/world/history/HistoricalDateRange.hpp"

// Regional/temporal crop availability with an introduction/spread note.
struct CropAvailability {
    std::string regionId;
    HistoricalDateRange dateRange;
    std::string note;
    EvidenceLevel evidence = EvidenceLevel::Unspecified;
    float confidence = 0.5f;
    bool hardConstraint = true;

    bool valid() const;
    bool contains(const std::string& region, int year) const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
