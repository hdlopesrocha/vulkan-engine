#pragma once

#include "src/world/civilizations/ReligiousBuilding.hpp"

class ReligiousBuildingGenerator {
public:
    static ReligiousBuilding generate(const HistoricalDatabase& db,
                                      const ReligiousBuildingConfig& config,
                                      std::string* error = nullptr);
    static int resolveYear(const HistoricalDatabase& db,
                           const ReligiousBuildingConfig& config,
                           const HistoricalStyle* style);
};
