#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"

// Livestock/pasture spatial record (infrastructure first; no animal renderer).
struct LivestockHerd {
    std::string id;
    std::string species; // cattle, sheep, goats, pigs, horses, donkeys, mules, poultry, oxen, dairy cattle
    int count = 0;
    float pastureArea = 0.0f;
    std::string enclosureType; // stone wall, fence, open pasture, fold, stye
    glm::vec3 pastureCenter{0.0f};
    glm::vec3 pastureSize{10.0f, 0.1f, 10.0f};
    std::string shelterId;
    std::string waterSourceId;
    std::string seasonalNote;

    bool valid() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
