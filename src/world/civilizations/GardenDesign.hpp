#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/civilizations/ArchitecturalPlan.hpp"
#include "src/world/civilizations/ArchitecturalValidationReport.hpp"
#include "src/world/civilizations/GardenConfig.hpp"
#include "src/world/civilizations/GardenLayoutProfile.hpp"
#include "src/world/civilizations/GardenPlanting.hpp"
#include "src/world/civilizations/GardenStructure.hpp"
#include "src/world/civilizations/GardenWaterFeature.hpp"
#include "src/world/history/HistoricalDatabase.hpp"

struct GardenDesign {
    GardenConfig config;
    GardenLayoutProfile profile;
    ArchitecturalPlan plan;             // SDF primitives/rooms/provenance
    std::vector<GardenPlanting> plantings;
    std::vector<GardenWaterFeature> waterFeatures;
    std::vector<GardenStructure> structures;
    ArchitecturalValidationReport validation;
    std::string resolvedTraditionId;
    std::string resolvedPeriodId;
    std::string resolvedRegionId;
    int resolvedYear = -1000000;
    EvidenceLevel evidence = EvidenceLevel::Unspecified;
    int terraceCount = 1;
    float terraceDrop = 0.0f;

    uint64_t contentHash() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
    std::string serialize() const;
    std::string serializeModelDocument() const;
    bool valid() const { return validation.valid() && !plan.primitives.empty(); }
};
