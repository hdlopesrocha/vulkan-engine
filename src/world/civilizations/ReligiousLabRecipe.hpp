#pragma once

#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/civilizations/ReligiousBuildingConfig.hpp"

struct ReligiousLabRecipe {
    static constexpr const char* kSceneKind = "religious-architecture-lab";
    std::vector<ReligiousBuildingConfig> entries;
    float spacingMeters = 5.0f;
    bool includeGround = true;
    bool fromJson(const geojson::Value& value);
    geojson::Value toJson() const;
    bool valid() const;
};
