#pragma once

#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/civilizations/ResidentialBuildingConfig.hpp"

// Recipe block serialized under sceneConfiguration.architectureLab in a
// .vkscene document. Holds one or more residential building configurations
// (side-by-side comparison) and layout spacing.
struct ArchitectureLabRecipe {
    static constexpr const char* kSceneKind = "architecture-lab";
    std::vector<ResidentialBuildingConfig> entries;
    float spacingMeters = 4.0f;
    bool includeGround = true;

    bool fromJson(const geojson::Value& value);
    geojson::Value toJson() const;
    bool valid() const;
};
