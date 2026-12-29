#pragma once

#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/civilizations/AgriculturalLandscapeConfig.hpp"

struct AgricultureLabRecipe {
    static constexpr const char* kSceneKind = "agriculture-lab";
    std::vector<AgriculturalLandscapeConfig> entries;
    float spacingMeters = 15.0f;
    bool includeGround = true;
    bool fromJson(const geojson::Value& value);
    geojson::Value toJson() const;
    bool valid() const;
};
