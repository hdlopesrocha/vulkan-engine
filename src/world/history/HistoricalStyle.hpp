#pragma once

#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/history/HistoricalEvidence.hpp"
#include "src/world/history/RegionDateApplicability.hpp"
#include "src/world/history/StyleCharacteristics.hpp"

// Architectural style/language; periodIds/regionIds are convenience links,
// while applicability stores the precise regional/chronological windows.
struct HistoricalStyle {
    std::string id;
    std::string name;
    std::string description;
    std::vector<std::string> periodIds;
    std::vector<std::string> regionIds;
    std::vector<std::string> parentStyleIds;
    std::vector<std::string> influenceStyleIds;
    std::vector<std::string> typologyIds;
    std::vector<std::string> exampleIds;
    std::vector<RegionDateApplicability> applicability;
    StyleCharacteristics characteristics;
    HistoricalEvidence evidence;

    bool valid() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
