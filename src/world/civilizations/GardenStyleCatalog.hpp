#pragma once

#include "src/world/civilizations/GardenLayoutProfile.hpp"

class GardenStyleCatalog {
public:
    static GardenLayoutProfile resolve(const HistoricalDatabase& db,
                                       const GardenConfig& config);
    static std::string traditionForTypology(const std::string& typologyId);
    static std::vector<std::string> supportedTypologies();
};
