#pragma once

#include "src/world/civilizations/BuildingGenerationResult.hpp"
#include "src/world/civilizations/BuildingRequest.hpp"
#include "src/world/civilizations/BuildingTypologyRegistry.hpp"
#include "src/world/history/HistoricalDatabase.hpp"

// Shared request -> typology registry -> programme -> existing generator ->
// ArchitecturalPlan -> validation pipeline. Resolution never substitutes a
// generic house for an unsupported typology or silently falls back on unknown
// styles/periods; every failure returns an explicit status and diagnostic.
class BuildingTypologyResolver {
public:
    BuildingTypologyResolver(const HistoricalDatabase& db,
                             const BuildingTypologyRegistry& registry);

    BuildingGenerationResult resolve(const BuildingRequest& request) const;

    static BuildingGenerationResult resolve(const HistoricalDatabase& db,
                                            const BuildingTypologyRegistry& registry,
                                            const BuildingRequest& request);

private:
    const HistoricalDatabase* db_ = nullptr;
    const BuildingTypologyRegistry* registry_ = nullptr;
};
