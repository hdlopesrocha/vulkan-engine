#pragma once

#include "src/world/civilizations/GardenDesign.hpp"

class GardenGenerator {
public:
    static GardenDesign generate(const HistoricalDatabase& db,
                                 const GardenConfig& config,
                                 std::string* error = nullptr);
    static int resolveYear(const HistoricalDatabase& db,
                           const GardenConfig& config,
                           const GardenLayoutProfile& profile);
};
