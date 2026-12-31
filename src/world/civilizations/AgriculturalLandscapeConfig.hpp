#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"

// Input recipe for the procedural historical agriculture/rural landscape generator.
struct AgriculturalLandscapeConfig {
    std::string systemId;      // optional explicit DB AgriculturalSystem id
    std::string tradition;     // optional alias: douro, minho, beira, tras-os-montes, alentejo, algarve, ribatejo, madeira, azores, open-field, roman-estate, portuguese-farm, huerta
    std::string regionId = "portugal-douro";
    std::string periodId;
    std::vector<std::string> cultureIds;
    int year = -1000000;
    uint64_t seed = 1;
    std::string terrainType;   // hillside, valley, plain, mountain, coastal, volcanic (empty = system default)
    float slopeDeg = -1.0f;    // negative = system default
    float width = 0.0f;        // 0 = system default range
    float depth = 0.0f;
    std::vector<std::string> cropIds;       // optional explicit crop palette (still availability-filtered)
    std::vector<std::string> preferredTrees;
    std::string fieldLayout;   // optional override: terraces, irregular, strip, open-field, grid, alluvial, montado, levadas
    float parcelSizeScale = 1.0f;
    float cropDensity = 0.6f;
    bool irrigationEnabled = true;
    bool livestockEnabled = true;
    bool includeFarmBuildings = true;
    bool includeBoundaries = true;
    std::string season = "summer"; // spring, summer, autumn, winter
    int growthMonth = -1;      // 0 = derive from season
    int detailLevel = 1;
    bool includeResidentialBuildings = true;
    bool orchardEnabled = true;   // orchard grids and fruit-tree fallbacks
    bool vineyardEnabled = true;  // vineyard parcels and rows

    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
