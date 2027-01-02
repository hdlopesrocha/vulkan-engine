#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/civilizations/AgriculturalLandscapeConfig.hpp"
#include "src/world/civilizations/ReligiousBuildingConfig.hpp"
#include "src/world/civilizations/ResidentialBuildingConfig.hpp"

// Common building-program request. Shared historical context fields plus
// optional existing generator-specific config blocks; conversion helpers merge
// the common fields over those configs without duplicating every generator
// parameter here. Unset detailLevel (-1) / optional flags keep the existing
// generator config value.
struct BuildingRequest {
    std::string typologyId;
    std::string styleId;
    std::string regionId;
    std::string periodId;
    std::vector<std::string> cultureIds;
    int year = -1000000;
    uint64_t seed = 1;
    int detailLevel = -1; // -1 = keep existing generator config/default
    std::optional<bool> includeInterior;
    std::optional<bool> includeOutbuilding;
    std::optional<bool> allowSpeculative;
    std::optional<ResidentialBuildingConfig> residential;
    std::optional<ReligiousBuildingConfig> religious;
    std::optional<AgriculturalLandscapeConfig> agriculture;

    ResidentialBuildingConfig toResidentialConfig() const;
    ReligiousBuildingConfig toReligiousConfig() const;
    AgriculturalLandscapeConfig toAgriculturalConfig() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
