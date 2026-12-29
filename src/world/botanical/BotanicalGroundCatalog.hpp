#pragma once

#include <span>
#include <string_view>

#include "src/world/botanical/BotanicalGroundSpeciesProfile.hpp"

class BotanicalGroundCatalog {
public:
    static std::span<const BotanicalGroundSpeciesProfile> profiles();
    static const BotanicalGroundSpeciesProfile* find(std::string_view id);
    static const BotanicalGroundSpeciesProfile& profileFor(std::string_view id);
    static bool validateAll(std::string* error = nullptr);
};
