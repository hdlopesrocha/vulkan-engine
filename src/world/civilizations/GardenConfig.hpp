#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"

// Input recipe for the procedural historical garden/landscape generator.
struct GardenConfig {
    std::string typologyId = "portuguese-baroque"; // roman-peristyle, medieval-cloister, islamic-courtyard, portuguese-renaissance, portuguese-baroque, portuguese-estate, italian-renaissance, french-formal, english-landscape, romantic-picturesque, victorian-public, botanical, mediterranean-terraced, kitchen-garden
    std::string traditionId; // optional explicit DB GardenTradition id
    std::string styleId;     // optional related architecture style
    std::string periodId;
    std::string regionId = "portugal-estremadura";
    std::vector<std::string> cultureIds;
    int year = -1000000;
    uint64_t seed = 1;
    float width = 0.0f;
    float depth = 0.0f;
    float slopeDeg = 0.0f;
    bool waterEnabled = true;
    float waterFeatureDensity = 0.5f;
    float plantingDensity = 0.5f;
    std::vector<std::string> preferredTrees;
    std::vector<std::string> preferredShrubs;
    std::vector<std::string> preferredFlowers;
    std::string season = "summer";
    int detailLevel = 1;
    bool includeArchitecture = true;
    std::string layoutStyle; // optional override: geometric, axial, organic, terraced, courtyard

    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
