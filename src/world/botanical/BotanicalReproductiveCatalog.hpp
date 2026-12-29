#pragma once

#include <span>
#include <string_view>

#include "src/world/botanical/BotanicalReproductiveProfile.hpp"

class BotanicalReproductiveCatalog {
public:
    static std::span<const BotanicalReproductiveProfile> profiles();
    static const BotanicalReproductiveProfile* find(std::string_view speciesId);
    static const BotanicalReproductiveProfile& profileFor(
        std::string_view speciesId);
    static bool validateAll(std::string* error = nullptr);
};
