#pragma once

#include <string>

#include "src/world/civilizations/ResidentialBuilding.hpp"

// Deterministic historically grounded residential building generator.
// Pipeline: typology -> period/year -> cultural/regional influence -> style
// resolution -> proportions -> structural layout -> walls/floors -> roof ->
// openings/features -> materials/details -> validation -> plan.
class ResidentialBuildingGenerator {
public:
    static ResidentialBuilding generate(const HistoricalDatabase& db,
                                        const ResidentialBuildingConfig& config,
                                        std::string* error = nullptr);
    static int resolveYear(const HistoricalDatabase& db,
                           const ResidentialBuildingConfig& config,
                           const HistoricalStyle* style);
};
