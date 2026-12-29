#pragma once

#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/history/CropAvailability.hpp"
#include "src/world/history/HistoricalEvidence.hpp"

// Crop species with historical availability, climate/soil/water needs,
// seasonal calendar, rotation role and landscape forms.
struct Crop {
    std::string id;
    std::string name;
    std::string scientificName;
    std::string category;
    std::string description;
    std::vector<std::string> originRegionIds;
    int notBeforeYear = -1000000;
    std::string notBeforeNote;
    std::vector<CropAvailability> availability;
    std::string climateSuitability;
    std::string soilNotes;
    std::string waterNeeds;
    std::vector<int> sowMonths;
    std::vector<int> harvestMonths;
    std::vector<std::string> growthStages;
    std::string plantingDensity;
    float rowSpacingMeters = 0.0f;
    float plantSpacingMeters = 0.0f;
    std::vector<std::string> rotationRole;
    std::vector<std::string> rotationCompatibility;
    std::vector<std::string> cultivationTechniques;
    std::vector<std::string> landscapeForms;
    HistoricalEvidence evidence;

    bool valid() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
