#pragma once

#include "src/world/civilizations/ReligiousBuilding.hpp"

class ReligiousArchitectureValidator {
public:
    static ArchitecturalValidationReport validate(const HistoricalDatabase* db,
                                                  const ReligiousBuildingConfig& config,
                                                  const ReligiousArchitectureProfile& profile,
                                                  const ArchitecturalPlan& plan,
                                                  int resolvedYear);
};
