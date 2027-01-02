#pragma once

#include "src/world/civilizations/BuildingGenerationResult.hpp"
#include "src/world/civilizations/BuildingProgram.hpp"
#include "src/world/civilizations/BuildingRequest.hpp"
#include "src/world/history/HistoricalDatabase.hpp"

// Adapter wrapping AgricultureGenerator behind the shared contract. The
// programme returns the complete agricultural landscape plan (including the
// main residential building and farm structures generated inside it); there is
// no synthetic standalone farm-building extraction here.
class AgriculturalLandscapeProgram {
public:
    static BuildingProgramDescriptor descriptor();
    static BuildingProgram program();
    static BuildingGenerationResult generate(const HistoricalDatabase& db,
                                             const BuildingRequest& request);
};
