#pragma once

#include <span>
#include <string_view>

#include "src/world/botanical/BotanicalWindProfile.hpp"

class BotanicalWindCatalog {
public:
    static std::span<const BotanicalWindProfile> profiles();
    static const BotanicalWindProfile* find(std::string_view speciesId);
    static const BotanicalWindProfile& profileFor(std::string_view speciesId);
    static bool validateAll(std::string* error = nullptr);
};
