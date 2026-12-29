#pragma once

#include "src/world/civilizations/AgriculturalLandscapeConfig.hpp"
#include "src/world/civilizations/AgriculturalProfile.hpp"
#include "src/world/history/HistoricalDatabase.hpp"

class AgriculturalSystemCatalog {
public:
    static AgriculturalProfile resolve(const HistoricalDatabase& db,
                                       const AgriculturalLandscapeConfig& config);
    static std::string systemForAlias(const std::string& alias);
    static std::string systemForRegion(const std::string& regionId);
    static std::vector<std::string> supportedSystems();
    static std::vector<std::string> aliases();
};
