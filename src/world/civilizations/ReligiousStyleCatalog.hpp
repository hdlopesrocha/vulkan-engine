#pragma once

#include "src/world/civilizations/ReligiousArchitectureProfile.hpp"
#include "src/world/civilizations/ReligiousBuildingConfig.hpp"
#include "src/world/history/HistoricalDatabase.hpp"

class ReligiousStyleCatalog {
public:
    static ReligiousArchitectureProfile resolve(const HistoricalDatabase& db,
                                                const ReligiousBuildingConfig& config);
    static std::vector<std::string> supportedConfigurations();
};
