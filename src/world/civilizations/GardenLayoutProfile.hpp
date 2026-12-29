#pragma once

#include <string>
#include <vector>

#include "src/world/civilizations/GardenConfig.hpp"
#include "src/world/history/HistoricalDatabase.hpp"

// Resolved historical garden tradition and spatial composition template.
struct GardenLayoutProfile {
    std::string typologyId;
    std::string traditionId;
    std::string styleId;
    std::string regionId;
    std::string geometry;       // geometric, axial, organic, terraced, courtyard, radial
    std::string enclosure;
    std::string axes;
    std::string symmetry;
    std::string terrainAdaptation;
    std::string waterRelationship;
    std::vector<std::string> elementTypes;
    std::vector<std::string> plantingSystems;
    std::vector<std::string> allowedPlantIds;
    std::vector<std::string> provenance;
    std::vector<std::string> warnings;
    float widthMin = 12.0f, widthMax = 18.0f;
    float depthMin = 10.0f, depthMax = 16.0f;
    bool formal = false;
    bool courtyard = false;
    bool terraced = false;
    bool organic = false;
    bool cloister = false;
    bool productive = false;
    bool publicPark = false;
    bool botanical = false;
    bool hasWaterCentre = false;
    bool hasCanal = false;
    bool hasArcade = false;
    bool hasParterre = false;
    bool hasGrove = false;
    bool hasOrchard = false;
    bool includesKitchenGarden = false;
    bool azulejoFeatures = false;
    bool rusticStone = false;
    int defaultTerraces = 1;
    float targetPlantDensity = 0.5f;
};
