#pragma once

#include "src/world/civilizations/AgriculturalLandscapeDesign.hpp"

class AgricultureValidator {
public:
    static ArchitecturalValidationReport validate(const HistoricalDatabase* db,
                                                  const AgriculturalLandscapeConfig& config,
                                                  const AgriculturalProfile& profile,
                                                  const AgriculturalLandscapeDesign& design,
                                                  int resolvedYear);
};
