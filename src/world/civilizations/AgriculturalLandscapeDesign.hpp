#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/civilizations/AgriculturalBuilding.hpp"
#include "src/world/civilizations/AgriculturalLandscapeConfig.hpp"
#include "src/world/civilizations/AgriculturalPlanting.hpp"
#include "src/world/civilizations/AgriculturalProfile.hpp"
#include "src/world/civilizations/AgriculturalStructure.hpp"
#include "src/world/civilizations/ArchitecturalPlan.hpp"
#include "src/world/civilizations/ArchitecturalValidationReport.hpp"
#include "src/world/civilizations/FieldParcel.hpp"
#include "src/world/civilizations/IrrigationFeature.hpp"
#include "src/world/civilizations/LivestockHerd.hpp"
#include "src/world/history/HistoricalDatabase.hpp"

struct AgriculturalLandscapeDesign {
    AgriculturalLandscapeConfig config;
    AgriculturalProfile profile;
    ArchitecturalPlan plan;
    std::vector<FieldParcel> parcels;
    std::vector<AgriculturalPlanting> plantings;
    std::vector<IrrigationFeature> irrigation;
    std::vector<AgriculturalStructure> structures;
    std::vector<AgriculturalBuilding> buildings;
    std::vector<LivestockHerd> livestock;
    ArchitecturalValidationReport validation;
    std::string resolvedSystemId;
    std::string resolvedPeriodId;
    std::string resolvedRegionId;
    int resolvedYear = -1000000;
    EvidenceLevel evidence = EvidenceLevel::Unspecified;
    std::string season;
    int growthMonth = 7;
    int terraceCount = 1;
    float terraceDrop = 0.0f;

    uint64_t contentHash() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
    std::string serialize() const;
    std::string serializeModelDocument() const;
    bool valid() const { return validation.valid() && !plan.primitives.empty(); }
};
