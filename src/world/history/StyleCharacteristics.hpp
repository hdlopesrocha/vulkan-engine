#pragma once

#include <string>
#include <utility>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"

// Historical architectural recognition criteria. These are descriptive
// attributes and proportional ranges, never geometry code.
struct StyleCharacteristics {
    std::vector<std::string> structuralSystems;
    std::vector<std::string> materialIds;
    std::vector<std::string> techniqueIds;
    std::vector<std::string> roofForms;
    std::vector<std::string> wallConstruction;
    std::vector<std::string> openingTypes;
    std::vector<std::string> archAndVaultTypes;
    std::vector<std::string> columnOrders;
    std::vector<std::string> decorativeElements;
    std::vector<std::string> typicalLayouts;
    std::vector<std::string> regionalVariationNotes;
    // Named dimension/proportion ranges [min, max].
    std::vector<std::pair<std::string, std::pair<float, float>>> proportionRanges;

    bool valid() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
