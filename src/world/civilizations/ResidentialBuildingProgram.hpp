#pragma once

#include "src/world/civilizations/BuildingGenerationResult.hpp"
#include "src/world/civilizations/BuildingProgram.hpp"
#include "src/world/civilizations/BuildingRequest.hpp"
#include "src/world/history/HistoricalDatabase.hpp"

// Adapter wrapping the existing ResidentialBuildingGenerator behind the
// shared building-program contract. Direct generator APIs remain unchanged.
class ResidentialBuildingProgram {
public:
    static BuildingProgramDescriptor descriptor();
    static BuildingProgram program();
    static BuildingGenerationResult generate(const HistoricalDatabase& db,
                                             const BuildingRequest& request);
};
