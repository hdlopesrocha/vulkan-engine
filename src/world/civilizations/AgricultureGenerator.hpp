#pragma once

#include "src/world/civilizations/AgriculturalLandscapeDesign.hpp"

class AgricultureGenerator {
public:
    static AgriculturalLandscapeDesign generate(const HistoricalDatabase& db,
                                                const AgriculturalLandscapeConfig& config,
                                                std::string* error = nullptr);
    static int resolveYear(const HistoricalDatabase& db,
                           const AgriculturalLandscapeConfig& config,
                           const AgriculturalProfile& profile);
};
