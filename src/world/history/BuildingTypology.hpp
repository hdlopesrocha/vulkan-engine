#pragma once

#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/history/HistoricalEvidence.hpp"
#include "src/world/history/RegionDateApplicability.hpp"

// Functional/spatial building or structure typology, independent of style.
struct BuildingTypology {
    std::string id;
    std::string name;
    std::string category;
    std::string description;
    std::string parentId;
    std::vector<std::string> compatibleStyleIds;
    std::vector<std::string> typicalSpaces;
    std::vector<std::string> planTraits;
    std::vector<std::string> structuralTraits;
    std::vector<RegionDateApplicability> availability;
    std::vector<std::string> exampleIds;
    HistoricalEvidence evidence;

    bool valid() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
