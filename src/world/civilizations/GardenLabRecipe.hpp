#pragma once

#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/civilizations/GardenConfig.hpp"

struct GardenLabRecipe {
    static constexpr const char* kSceneKind = "garden-lab";
    std::vector<GardenConfig> entries;
    float spacingMeters = 8.0f;
    bool includeGround = true;
    bool fromJson(const geojson::Value& value);
    geojson::Value toJson() const;
    bool valid() const;
};
