#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/civilizations/ReligiousTradition.hpp"

// Input recipe for the procedural religious architecture generator.
struct ReligiousBuildingConfig {
    std::string typologyId = "parish-church"; // rural-chapel, parish-church, cathedral, basilica, monastery, convent, abbey, pilgrimage-church, collegiate-church, orthodox-church, mosque, synagogue
    std::string styleId = "portuguese-romanesque";
    std::string periodId;
    std::string regionId = "portugal-minho";
    std::vector<std::string> cultureIds;
    ReligiousTradition tradition = ReligiousTradition::Catholic;
    int year = -1000000;
    uint64_t seed = 1;
    int towers = -1;           // -1 = profile default
    int naveBays = 0;          // 0 = profile default
    int aisles = -1;           // -1 = profile default, 0/1/2
    bool transept = true;
    bool choir = true;
    bool dome = false;         // requested dome (profile may force it)
    bool monastery = false;    // attach cloister/monastic complex
    bool cloister = false;
    bool crypt = false;
    float width = 0.0f;
    float length = 0.0f;
    float naveHeight = 0.0f;
    float decorationDensity = -1.0f;
    int detailLevel = 1;
    bool includeInterior = true;

    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
