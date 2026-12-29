#pragma once

#include "src/world/civilizations/GardenDesign.hpp"

class GardenValidator {
public:
    static ArchitecturalValidationReport validate(const HistoricalDatabase* db,
                                                  const GardenConfig& config,
                                                  const GardenLayoutProfile& profile,
                                                  const GardenDesign& design,
                                                  int resolvedYear);
};
