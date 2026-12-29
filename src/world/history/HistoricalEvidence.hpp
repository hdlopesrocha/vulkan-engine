#pragma once

#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/history/EvidenceLevel.hpp"

// Evidence and confidence metadata carried by historical assertions.
struct HistoricalEvidence {
    EvidenceLevel level = EvidenceLevel::Unspecified;
    float confidence = 0.5f;
    std::string note;
    std::vector<std::string> sourceRefs;

    bool valid() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
