#pragma once

#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/civilizations/BuildingCapabilityState.hpp"

// One explicit capability record per HistoricalDatabase BuildingTypology.
// Holds database identity, capability state, program/generator reference,
// documented style and availability constraints, limitations and the
// diagnostic used when a request cannot be dispatched.
struct BuildingTypologyCapability {
    std::string typologyId;
    std::string typologyName;
    std::string databaseId;
    std::string category;
    BuildingCapabilityState state = BuildingCapabilityState::Unsupported;
    std::string programId;
    std::string generatorId;
    bool dispatchable = false;
    bool standaloneBuilding = false;
    std::vector<std::string> compatibleStyleIds;
    std::vector<std::string> availabilityRegionIds;
    std::vector<std::string> limitations;
    std::string diagnostic;

    bool valid() const;
    geojson::Value toJson() const;
};
