#pragma once

#include <span>
#include <string_view>

#include "src/world/botanical/BotanicalGrowthProfile.hpp"

class BotanicalGrowthCatalog {
public:
    static std::span<const BotanicalGrowthProfile> profiles();
    static const BotanicalGrowthProfile* find(std::string_view speciesId);
    static const BotanicalGrowthProfile& profileFor(std::string_view speciesId);
    static bool validateAll(std::string* error = nullptr);
};
