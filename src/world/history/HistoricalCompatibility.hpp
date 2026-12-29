#pragma once

#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/history/EvidenceLevel.hpp"

// One weighted compatibility result returned by historical queries.
struct HistoricalCompatibility {
    std::string id;
    double score = 0.0;
    bool hardRejected = false;
    std::string reason;
    EvidenceLevel evidence = EvidenceLevel::Unspecified;
    float confidence = 0.0f;
    std::vector<std::string> provenance;

    geojson::Value toJson() const;
};
