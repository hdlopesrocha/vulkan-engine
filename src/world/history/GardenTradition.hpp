#pragma once

#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/history/HistoricalEvidence.hpp"
#include "src/world/history/RegionDateApplicability.hpp"

// Designed landscape/garden tradition with spatial-composition traits.
struct GardenTradition {
    std::string id;
    std::string name;
    std::string description;
    std::vector<std::string> periodIds;
    std::vector<std::string> regionIds;
    std::vector<std::string> cultureIds;
    std::string geometry;
    std::string enclosure;
    std::string axes;
    std::string symmetry;
    std::string terrainAdaptation;
    std::string waterRelationship;
    std::vector<std::string> elementTypes;
    std::vector<std::string> plantingSystems;
    std::vector<std::string> plantIds;
    std::vector<RegionDateApplicability> availability;
    std::vector<std::string> exampleIds;
    HistoricalEvidence evidence;

    bool valid() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
