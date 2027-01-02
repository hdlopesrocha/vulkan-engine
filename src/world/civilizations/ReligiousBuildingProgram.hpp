#pragma once

#include "src/world/civilizations/BuildingGenerationResult.hpp"
#include "src/world/civilizations/BuildingProgram.hpp"
#include "src/world/civilizations/BuildingRequest.hpp"
#include "src/world/history/HistoricalDatabase.hpp"

// Adapter wrapping ReligiousBuildingGenerator behind the shared contract.
// Non-database generator aliases (e.g. orthodox-church) remain direct-generator
// features and are not silently mapped by the registry.
class ReligiousBuildingProgram {
public:
    static BuildingProgramDescriptor descriptor();
    static BuildingProgram program();
    static BuildingGenerationResult generate(const HistoricalDatabase& db,
                                             const BuildingRequest& request);
};
