#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"

// Input recipe for the deterministic residential building generator.
struct ResidentialBuildingConfig {
    std::string typologyId = "house";
    std::string styleId = "portuguese-vernacular";
    std::string periodId;
    std::string regionId = "portugal-minho";
    std::vector<std::string> cultureIds;
    int year = -1000000; // sentinel unknown; resolved from period when unset
    uint64_t seed = 1;
    int floors = 0;      // 0 = style default
    float width = 0.0f;  // 0 = style range
    float depth = 0.0f;
    float wallThickness = 0.0f;
    float roofPitchDeg = -1.0f;
    std::string roofType; // empty = style default; gable, hip, flat, thatch
    int detailLevel = 1;  // 0 massing, 1 standard, 2 detailed
    bool includeInterior = true;
    bool includeOutbuilding = true;
    bool allowSpeculative = false;

    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
